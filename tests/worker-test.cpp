// SPDX-License-Identifier: GPL-2.0-or-later
#define NOMINMAX
#include "client.hpp"
#include "addon-files.hpp"
#include <cstdio>
#include <future>
#include <thread>
#include <fstream>
#include <filesystem>
using namespace act;
static bool done(Client &c, bool success)
{
	Poll p;
	do {
		Sleep(1);
		p = c.poll(3000);
	} while (p == Poll::Pending);
	return p == (success ? Poll::Applied : Poll::Failed);
}
// Exercise the ZIP path without the OBS frontend. No script or path goes into logs.
static int playPackage(const wchar_t *worker, const wchar_t *path, int frames, bool waitAfterLoad = false, bool holdRead = false)
{
	std::ifstream in(std::filesystem::path(path), std::ios::binary);
	if (!in)
		return 11;
	std::string bytes(std::istreambuf_iterator<char>(in), {});
	Client c;
	if (!c.start(worker)) {
		printf("launch=%s error=0x%08lx\n", c.failureAt, c.failure);
		return 12;
	}
	// Without the archive server a bundle request stays pending until the session ends.
	if (!holdRead && !c.archives.open(path, bytes))
		return 13;
	if (!c.submit(Action::Load, 1, 1, nullptr, {}, bytes) || !done(c, true)) {
		DWORD code;
		if (std::string_view(c.failureReason) == "worker-exited" && GetExitCodeProcess(c.process.h, &code))
			printf("exit=0x%08lx ", code);
		if (c.result.failure == Failure::Png)
			printf("wic=%s hr=0x%08x ", c.result.imageError.name(), unsigned(c.result.imageError.hr));
		printf("load=%s detail=%s unsupported=%d\n", c.failureReason, c.detail, int(c.unsupported));
		return 13;
	}
	if (waitAfterLoad) {
		puts("loaded");
		fflush(stdout);
		getchar();
	}
	if (!c.submit(Action::Run, 1, 2) || !done(c, true)) {
		printf("run=%s detail=%s%s\n", c.failureReason, c.detail, c.evalSuffix().c_str());
		return 14;
	}
	if (frames) {
		Mask mask{};
		mask.fill(255);
		double total = 0, worst = 0;
		for (int i = 0; i < frames; i++) {
			if (!c.submit(Action::Update, 1, 3 + i, &mask, Rect::fit(1280, 720), {},
				      Levels{0.25f, 0.5f, 1}) ||
			    !done(c, true)) {
				printf("frame=%d detail=%s failure=%s\n", i, c.detail, c.failureReason);
				return 15;
			}
			double elapsed = ms(c.result.jsTicks);
			total += elapsed;
			worst = (std::max)(worst, elapsed);
		}
		printf("frames=%d mean_ms=%.5f max_ms=%.5f peak_bytes=%zu\n", frames, total / frames, worst,
		       c.peakBytes());
		if (holdRead) {
			const auto until = GetTickCount64() + 3000;
			while (!c.awaitingArchive() && GetTickCount64() < until)
				Sleep(1);
			if (!c.awaitingArchive() || c.bank->used)
				return 31;
		}
		if (!c.submit(Action::Stop, 1, 3 + frames) || !done(c, true))
			return 16;
	}
	printf("read=%llu decoded=%u bank=%u catalog=%u skipped=%u\n",c.archives.bytes.load(),c.result.decoded,c.bank->used,c.result.catalogBytes,c.result.skippedAddons);
	puts("PASS worker Load and Run");
	return 0;
}

int wmain(int argc, wchar_t **argv)
{
	// Report loader failures to the test runner without opening a Windows error dialog.
	SetErrorMode(GetErrorMode() | SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
	if (argc == 2 && !wcscmp(argv[1], L"--hold-profile")) {
		Handle mutex;
		if (openProfileMutex(mutex) || WaitForSingleObject(mutex.h, profileWaitMs) != WAIT_OBJECT_0)
			return 24;
		puts("locked");
		fflush(stdout);
		getchar(); // The parent closes the pipe after testing the contending process.
		return ReleaseMutex(mutex.h) ? 0 : 25;
	}
	if (argc == 4 && !wcscmp(argv[3], L"--abandon-profile")) {
		// Keep the handle alive after the owning thread exits without releasing it.
		Handle mutex;
		if (openProfileMutex(mutex))
			return 26;
		DWORD wait = WAIT_FAILED;
		std::thread owner([&] { wait = WaitForSingleObject(mutex.h, profileWaitMs); });
		owner.join();
		if (wait != WAIT_OBJECT_0)
			return 27;
		return playPackage(argv[1], argv[2], 1);
	}
	if (argc == 4 && !wcscmp(argv[3], L"--stop-during-read"))
		return playPackage(argv[1], argv[2], 2, false, true);
	if (argc == 5 && !wcscmp(argv[4], L"--wait-after-load"))
		return playPackage(argv[1], argv[2], _wtoi(argv[3]), true);
	if (argc == 3 || argc == 4)
		return playPackage(argv[1], argv[2], argc == 4 ? _wtoi(argv[3]) : 0);
	if (argc != 2)
		return 1;
	{
		auto wire = std::make_unique<Bank>();
		LocalBank local;
		wire->items[0] = {Kind::Image, 0, 4, 1, 1};
		wire->used = 4;
		wire->count = 1;
		wire->data[0] = 23;
		if (!local.copyFrom(*wire))
			return 32;
		wire->data[0] = 99;
		wire->items[0].offset = 1;
		if (local.copyFrom(*wire) || local.data[0] != 23 || local.items[0].offset)
			return 33;
		wire->used = mediaBytes + 1;
		if (local.copyFrom(*wire))
			return 34;
		wire->used = wire->count = 0;
		if (!local.copyFrom(*wire) || local.used || local.data)
			return 35;
	}
	// OBS restores independent sources concurrently at startup.
	for (int i = 0; i < 8; ++i) {
		auto launch = [&] {
			Client c;
			if (!c.start(argv[1])) {
				printf("concurrent launch failed %lu\n", c.failure);
				return false;
			}
			return c.submit(Action::Start, 1, 1, nullptr, {},
					"function start(){} function update(){} function render(){} function stop(){}") &&
			       done(c, true);
		};
		auto second = std::async(std::launch::async, launch);
		bool first = launch();
		if (!second.get() || !first)
			return 10;
	}
	{
		Process<Message> identity;
		identity.pending = 42;
		identity.run = 2;
		auto reply = std::make_unique<Reply>();
		reply->replyFrame = 42;
		reply->replyGeneration = 1;
		if (identity.matches(*reply))
			return 21;
		reply->replyGeneration = 2;
		if (!identity.matches(*reply))
			return 22;
		reply->replyFrame = 41;
		if (identity.matches(*reply))
			return 23;
	}
	Mask mask{};
	mask[0] = 255;
	for (auto fault : {"start", "update", "stop", "exception", "timeout", "normal"}) {
		std::string mode = fault;
		Client c;
		if (!c.start(argv[1])) {
			printf("startup failed %lu\n", c.failure);
			return 2;
		}
		std::string code =
			"let n=0;function start(){if(n)throw 1;}function update(dt){if(dt!==1/30||alphaAt(0,0)!==1)throw 2;n++}function render(){}function stop(){if(n!==2)throw 3;}";
		if (mode == "exception")
			code += "update=()=>{throw Error('test')};";
		else if (mode != "normal" && mode != "timeout")
			code += mode + "=()=>{while(true){}};";
		if (!c.submit(Action::Start, 1, 1, nullptr, {}, code))
			return 3;
		if (mode == "timeout") {
			if (c.poll(0) != Poll::Failed || std::string_view(c.failureReason) != "timeout")
				return 4;
			continue;
		}
		if (!done(c, mode != "start"))
			return 5;
		if (mode == "start")
			continue;
		bool ok = mode != "update" && mode != "exception";
		if (!c.submit(Action::Update, 1, 2, &mask, Rect::fit(1280, 720)) ||
		    c.submit(Action::Update, 1, 3, &mask) || !done(c, ok))
			return 6;
		if (!ok)
			continue;
		if (!c.submit(Action::Update, 1, 4, &mask, Rect::fit(1280, 720)) || !done(c, true))
			return 7;
		if (!c.submit(Action::Stop, 1, 5) || !done(c, mode != "stop"))
			return 8;
		if (mode == "normal" && (!c.submit(Action::Start, 2, 1, nullptr, {}, code) || !done(c, true)))
			return 9;
	}
	puts("PASS isolated lifecycle, interrupt, exception, timeout and restart");
}
