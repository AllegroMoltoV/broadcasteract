// SPDX-License-Identifier: GPL-2.0-or-later
#define NOMINMAX
#include <windows.h>
#include <cstdlib>
#include <memory>
#include "runtime.hpp"
#include "session.hpp"
#include "package.hpp"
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
	uint64_t generation = 0, count = 0, last = 0;
#ifdef ACT_PROBE
	unsigned traceIndex = 0;
#endif
	while (WaitForSingleObject(handle(2), INFINITE) == WAIT_OBJECT_0) {
#ifdef ACT_PROBE
		auto mark = p->traceEnabled && p->action == act::Action::Update && traceIndex < 160
				    ? &p->marks[traceIndex++] : nullptr;
		auto record = [](int64_t &field, int64_t value) { InterlockedExchange64(&field, value); };
		auto now = [] { LARGE_INTEGER t; QueryPerformanceCounter(&t); return t.QuadPart; };
		if (mark) {
			auto received = now();
			record(mark->generation, p->generation);
			record(mark->frame, p->frame);
			record(mark->receive, received);
			if (traceIndex == 21 && p->delayMs)
				Sleep(p->delayMs);
		}
#endif
		bool ok = false;
		p->reply.batch.count = 0;
		p->reply.failure = act::Failure::None;
		if (p->action == act::Action::Load && !generation && p->length < sizeof p->script) {
			ok = pkg.load(p->script, p->length, p->bank);
			if (!ok) {
				p->reply.failure = pkg.failure;
				p->reply.imageError = pkg.imageError;
			}
			if (ok) {
				generation = p->generation;
				p->reply.w = pkg.w;
				p->reply.h = pkg.h;
				p->reply.manual = pkg.manual;
				memcpy(p->reply.audioId, pkg.audioId.c_str(), pkg.audioId.size() + 1);
				memcpy(p->reply.id, pkg.id.c_str(), pkg.id.size() + 1);
			}
		} else if (p->action == act::Action::Run && !js && generation && generation == p->generation &&
			   !pkg.code.empty()) {
			js = std::make_unique<act::Runtime>();
			js->modern = pkg.modern;
			js->manual = pkg.manual;
			js->audioId = pkg.audioId;
			js->names = &pkg.names;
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
				js->sample = {};
				LARGE_INTEGER start, end;
				QueryPerformanceCounter(&start);
				if (mark)
					record(mark->begin, start.QuadPart);
#endif
				js->levels = p->levels;
				ok = js->step(p->alpha, p->rect);
#ifdef ACT_PROBE
				QueryPerformanceCounter(&end);
				if (mark)
					record(mark->end, end.QuadPart);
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
#ifdef ACT_PROBE
		if (mark)
			record(mark->signal, now());
		BOOL signalled = SetEvent(handle(3));
		if (mark)
			record(mark->signalled, signalled ? now() : -1);
		if (!signalled)
#else
		if (!SetEvent(handle(3)))
#endif
			return 4;
		if (!ok)
			return 5;
	}
	return 6;
}
