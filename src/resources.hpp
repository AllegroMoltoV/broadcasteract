// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "process.hpp"
#include "session.hpp"
#include <atomic>
#include <mutex>

namespace act {
// Local v1 wire layout shared with tools/resources.py. Two independent
// single-writer sequences; no control data ever flows back from the reader.
struct ResourceRow {
	volatile LONG seq;
	char uuid[40];
	unsigned status;
	uint64_t generation, tick, update;
	unsigned current[7], peak[7];
	volatile LONG audioSeq;
	unsigned effects, music, high;
	uint64_t audioGeneration, audioTick;
};
static_assert(sizeof(ResourceRow)==160);
struct ResourceTable {
	Handle mapping;
	ResourceRow *rows = nullptr;
	std::mutex lock;
	static constexpr unsigned slots = 256;
	ResourceTable()
	{
		char flag[2]{};
		if (GetEnvironmentVariableA("ACT_RESOURCES", flag, 2)!=1 || flag[0]!='1') return;
		Handle token;
		alignas(TOKEN_USER) BYTE info[sizeof(TOKEN_USER)+SECURITY_MAX_SID_SIZE]{};
		DWORD size;
		if (!OpenProcessToken(GetCurrentProcess(),TOKEN_QUERY,&token.h) ||
		    !GetTokenInformation(token.h,TokenUser,info,sizeof info,&size)) return;
		alignas(ACL) BYTE aclBytes[sizeof(ACL)+sizeof(ACCESS_ALLOWED_ACE)+SECURITY_MAX_SID_SIZE]{};
		auto acl=reinterpret_cast<ACL *>(aclBytes);
		SECURITY_DESCRIPTOR sd;
		if (!InitializeAcl(acl,sizeof aclBytes,ACL_REVISION) ||
		    !AddAccessAllowedAce(acl,ACL_REVISION,SECTION_MAP_READ,reinterpret_cast<TOKEN_USER *>(info)->User.Sid) ||
		    !InitializeSecurityDescriptor(&sd,SECURITY_DESCRIPTOR_REVISION) ||
		    !SetSecurityDescriptorDacl(&sd,TRUE,acl,FALSE)) return;
		SECURITY_ATTRIBUTES sa{sizeof sa,&sd,FALSE};
		wchar_t name[96];
		swprintf_s(name,L"Local\\Broadcasteract.Resources.1.%lu",GetCurrentProcessId());
		mapping.h=CreateFileMappingW(INVALID_HANDLE_VALUE,&sa,PAGE_READWRITE,0,slots*sizeof(ResourceRow),name);
		if (!mapping.h || GetLastError()==ERROR_ALREADY_EXISTS) return;
		rows=static_cast<ResourceRow *>(MapViewOfFile(mapping.h,FILE_MAP_WRITE,0,0,0));
	}
	~ResourceTable(){ if(rows) UnmapViewOfFile(rows); }
};
struct Resources {
	ResourceRow *row=nullptr;
	std::atomic<uint64_t> running{0};
	static ResourceTable &table(){static ResourceTable t; return t;}
	explicit Resources(const char *uuid=nullptr)
	{
		if(!uuid || strlen(uuid)!=36) return;
		auto &t=table();
		if(!t.rows) return;
		std::lock_guard guard(t.lock);
		for(unsigned i=0;i<t.slots;i++){
			auto &r=t.rows[i];
			if(r.uuid[0]) continue;
			row=&r;
			InterlockedIncrement(&r.seq);
			memcpy(r.uuid,uuid,37);
			r.status=6;
			r.generation=r.tick=r.update=0;
			r.audioGeneration=r.audioTick=0;
			InterlockedIncrement(&r.seq);
			break;
		}
	}
	~Resources(){
		if(!row) return;
		std::lock_guard guard(table().lock);
		InterlockedIncrement(&row->seq);
		row->uuid[0]=0;
		InterlockedIncrement(&row->seq);
	}
	void state(unsigned status,uint64_t generation){
		if(!row) return;
		auto &r=*row;
		InterlockedIncrement(&r.seq);
		if(r.generation!=generation || status==2){
			r.generation=generation;
			r.tick=r.update=0;
			memset(r.peak,0,sizeof r.peak);
		}
		r.status=status;
		running.store(status==2?generation:0);
		InterlockedIncrement(&r.seq);
	}
	void frame(const BankHeader &bank,const Batch &batch,unsigned update){
		if(!row) return;
		unsigned sound=0;
		for(unsigned i=0;i<batch.count;i++) sound+=batch.ops[i].kind==Kind::Sound;
		unsigned values[]={bank.count,bank.used,bank.cost(),batch.count-sound,sound+batch.se.commands+batch.fadeCount,
		                   batch.music.commands+batch.bgm.commands,batch.commands()};
		auto &r=*row;
		InterlockedIncrement(&r.seq);
		r.update=update;
		r.tick=GetTickCount64();
		for(unsigned i=0;i<7;i++){
			r.current[i]=values[i];
			r.peak[i]=(std::max)(r.peak[i],values[i]);
		}
		InterlockedIncrement(&r.seq);
	}
	void audio(uint64_t generation,unsigned effects,unsigned music){
		if(!generation || generation!=running.load()) return;
		auto &r=*row;
		InterlockedIncrement(&r.audioSeq);
		if(r.audioGeneration!=generation) r.high=0;
		r.audioGeneration=generation;
		r.effects=effects;
		r.music=music;
		if(music<=maxVoices) r.high=(std::max)(r.high,effects+music);
		r.audioTick=GetTickCount64();
		InterlockedIncrement(&r.audioSeq);
	}
};
}
