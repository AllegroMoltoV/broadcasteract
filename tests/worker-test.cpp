// SPDX-License-Identifier: GPL-2.0-or-later
#define NOMINMAX
#include "client.hpp"
#include <cstdio>
#include <future>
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
int wmain(int argc, wchar_t **argv)
{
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
			if (c.poll(0) != Poll::Failed)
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
