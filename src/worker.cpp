// SPDX-License-Identifier: GPL-2.0-or-later
#define NOMINMAX
#include <windows.h>
#include <cstdlib>
#include <memory>
#include "runtime.hpp"
#include "session.hpp"
#include "bundles.hpp"
int main(int argc, char **argv)
{
	DWORD isolated = 0, n = 0;
	if (argc != 4 ||
	    !GetTokenInformation(GetCurrentProcessToken(), TokenIsAppContainer, &isolated, sizeof isolated, &n) ||
	    !isolated)
		return 2;
	auto handle = [&](int i) {
		return reinterpret_cast<HANDLE>(strtoull(argv[i], nullptr, 10));
	};
	auto p = static_cast<act::Message *>(MapViewOfFile(handle(1), FILE_MAP_ALL_ACCESS, 0, 0, sizeof(act::Message)));
	if (!p)
		return 3;
	if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED)))
		return 7;
	std::unique_ptr<act::Runtime> js;
	act::Package pkg{};
	std::unique_ptr<act::Bundles> bundles;
	uint64_t generation = 0, count = 0, last = 0;
	while (WaitForSingleObject(handle(2), INFINITE) == WAIT_OBJECT_0) {
#ifdef ACT_TRACE
		auto now = [] {
			LARGE_INTEGER t;
			QueryPerformanceCounter(&t);
			return t.QuadPart;
		};
		auto *mark = p->action == act::Action::Update ? &p->trace : nullptr;
		if (mark) {
			InterlockedExchange64(&mark->received, now());
			InterlockedExchange64(&mark->begin, 0);
			InterlockedExchange64(&mark->end, 0);
			InterlockedExchange64(&mark->signal, 0);
			InterlockedExchange64(&mark->signalled, 0);
			InterlockedExchange64(&mark->generation, p->generation);
			InterlockedExchange64(&mark->update, count + 1);
			InterlockedExchange64(&mark->frame, p->frame);
		}
#endif
		bool ok = false;
		p->reply.mediaChanged=0;
		p->reply.save.length = 0;
		p->reply.batch.count = 0;
		p->reply.batch.fadeCount = 0;
		p->reply.batch.bgm = {};
		p->reply.batch.se = {};
		p->reply.batch.music = {};
		p->reply.batch.music.volume = -1;
		p->reply.panel.count = 0;
		p->reply.failure = act::Failure::None;
		p->reply.eval = {};
		if (p->action == act::Action::Load && !generation && p->length < sizeof p->script) {
			ok = pkg.load(*p);
			p->reply.skippedAddons = pkg.skipped;
			if (!ok) {
				p->reply.failure = pkg.failure;
				p->reply.imageError = pkg.imageError;
			}
			if (ok) {
				generation = p->generation;
				p->reply.w = pkg.w;
				p->reply.h = pkg.h;
				p->reply.manual = pkg.manual;
				memcpy(p->reply.gameId, pkg.gameId.c_str(), pkg.gameId.size() + 1);
				memcpy(p->reply.audioId, pkg.audioId.c_str(), pkg.audioId.size() + 1);
				memcpy(p->reply.id, pkg.id.c_str(), pkg.id.size() + 1);
			}
		} else if (p->action == act::Action::Run && !js && generation && generation == p->generation &&
			   !pkg.code.empty()) {
			js = std::make_unique<act::Runtime>();
			js->initial = &p->initial;
			js->snapshot = &p->reply.save;
			js->saveState = p->saveState;
			js->manual = pkg.manual;
			js->audioId = pkg.audioId;
			js->names = &pkg.names;
			js->tones = pkg.hasMidi ? &pkg.tones : nullptr;
			js->media = &p->bank;
			js->packages = pkg.catalog;
			bundles=std::make_unique<act::Bundles>(pkg);
			js->bundles=bundles.get();
			js->batch = &p->reply.batch;
			ok = js->start(pkg.code.c_str(), pkg.code.size(), pkg.id.c_str(), pkg.w, pkg.h);
		} else if (p->action == act::Action::Start && !js && p->generation > generation &&
			   p->length < sizeof p->script) {
			p->script[p->length] = 0;
			js = std::make_unique<act::Runtime>();
			generation = p->generation;
			count = 0;
			ok = js->start(p->script, p->length);
		} else if (js && generation == p->generation && p->frame > last) {
			if (p->action == act::Action::Update) {
#ifdef ACT_PROBE
				if (p->delayMs)
					Sleep(p->delayMs);
				js->sample = {};
				LARGE_INTEGER start, end;
				QueryPerformanceCounter(&start);
#endif
				js->saveState = p->saveState;
				if(bundles) bundles->advance();
				js->levels = p->levels;
				js->dock.event = p->control;
#ifdef ACT_TRACE
				InterlockedExchange64(&mark->begin, now());
#endif
				ok = js->step(p->alpha, p->rect);
				if (ok && js->dock.panel.count)
					p->reply.panel = js->dock.panel;
#ifdef ACT_TRACE
				InterlockedExchange64(&mark->end, now());
#endif
#ifdef ACT_PROBE
				QueryPerformanceCounter(&end);
				p->reply.jsTicks = end.QuadPart - start.QuadPart;
				p->reply.sampleTicks = js->sample.QuadPart;
#endif
				if (ok)
					++count;
			} else if (p->action == act::Action::Stop) {
				ok = js->stop();
				js.reset();
			}
		}
		if (!ok && js) {
			p->reply.eval = js->eval;
			p->reply.failure = js->apiError != act::Failure::None ? js->apiError
					   : p->action == act::Action::Update ? act::Failure::Update
					   : p->action == act::Action::Stop   ? act::Failure::Stop
									      : js->failure;
		}
		p->reply.replyGeneration = p->generation;
		p->reply.replyFrame = last = p->frame;
		p->reply.updates = count;
		p->reply.ended = js && js->ended;
		p->reply.unsupported = pkg.unsupported;
		p->reply.ok = ok;
#ifdef ACT_TRACE
		if (mark)
			InterlockedExchange64(&mark->signal, now());
#endif
		if (!SetEvent(handle(3)))
			return 4;
#ifdef ACT_TRACE
		if (mark)
			InterlockedExchange64(&mark->signalled, now());
#endif
		if (!ok)
			return 5;
	}
	return 6;
}
