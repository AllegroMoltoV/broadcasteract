// SPDX-License-Identifier: GPL-2.0-or-later
#define NOMINMAX
#include "client.hpp"
#include "decode.hpp"
#include <cstdio>
#include <future>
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
static void imageError(ImageError error)
{
	const char *steps[] = {"bounds", "factory", "stream", "memory", "decoder", "initialize", "frame",
			       "size", "converter", "format", "copy"};
	printf("wic=%s hr=0x%08x ", error.step < std::size(steps) ? steps[error.step] : "unknown", unsigned(error.hr));
}

// Exercise the ZIP path without the OBS frontend. No script or path goes into logs.
static int playPackage(const wchar_t *worker, const wchar_t *path)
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
	if (!c.submit(Action::Load, 1, 1, nullptr, {}, bytes) || !done(c, true)) {
		if (c.result.failure == Failure::Png)
			imageError(c.result.imageError);
		printf("load=%s detail=%s\n", c.failureReason, c.detail);
		return 13;
	}
	if (!c.submit(Action::Run, 1, 2) || !done(c, true)) {
		printf("run=%s detail=%s\n", c.failureReason, c.detail);
		return 14;
	}
	puts("PASS worker Load and Run");
	return 0;
}

int wmain(int argc, wchar_t **argv)
{
	// Control with a trusted build fixture only. Never load a game or run scripts here.
	if (argc == 3 && !wcscmp(argv[1], L"--trusted-png")) {
		std::ifstream in(std::filesystem::path(argv[2]), std::ios::binary);
		if (!in || FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED)))
			return 15;
		std::string bytes(std::istreambuf_iterator<char>(in), {});
		auto bank = std::make_unique<Bank>();
		ImageError error{};
		bool ok = png(bytes, bank->items[0], *bank, error);
		CoUninitialize();
		if (!ok)
			imageError(error);
		puts(ok ? "PASS trusted PNG" : "FAIL trusted PNG");
		return ok ? 0 : 16;
	}
	if (argc == 3)
		return playPackage(argv[1], argv[2]);
	if (argc != 2)
		return 1;
	// OBS restores independent sources concurrently at startup.
	for (int i = 0; i < 8; ++i) {
		auto launch = [&] {
			Client c;
			if (!c.start(argv[1])) {
				printf("concurrent launch failed %lu\n", c.failure);
				return false;
			}
			return c.submit(Action::Start, 1, 1, nullptr, {},
					"function start(){} function update(){} function stop(){}") &&
			       done(c, true);
		};
		auto second = std::async(std::launch::async, launch);
		bool first = launch();
		if (!second.get() || !first)
			return 10;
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
			"let n=0;function start(){if(n)throw 1;}function update(dt){if(dt!==1/30||alphaAt(0,0)!==1)throw 2;n++}function stop(){if(n!==2)throw 3;}";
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
