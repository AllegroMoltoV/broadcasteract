// SPDX-License-Identifier: GPL-2.0-or-later
#define NOMINMAX
#include <windows.h>
#include <cstdlib>
#include "packet.hpp"
#include "runtime.hpp"
#include <memory>
namespace {
// Pack the probe's JS state and the evaluated alpha into one test result.
constexpr char script[] = R"(
let count;
function start(){count=0;}
function stop(){}
function input(id){
 if(id!=="player")throw new Error("Unknown input");
 return {alphaAt};
}
function update(dt){
 if(dt!==1/30)throw new Error("Unexpected step");
 const a=input("player").alphaAt(258,270);
 return (++count)*256 + Math.round(a*255);
}
)";
} // namespace
int main(int argc, char **argv)
{
	DWORD isolated = 0, n = 0;
	if (argc != 5 ||
	    !GetTokenInformation(GetCurrentProcessToken(), TokenIsAppContainer, &isolated, sizeof isolated, &n) ||
	    !isolated)
		return 2;
	auto handle = [&](int i) {
		return reinterpret_cast<HANDLE>(strtoull(argv[i], nullptr, 10));
	};
	auto p = static_cast<act::Packet *>(MapViewOfFile(handle(1), FILE_MAP_ALL_ACCESS, 0, 0, sizeof(act::Packet)));
	if (!p)
		return 3;
	uint64_t generation = 0;
	unsigned updates = 0;
	std::unique_ptr<act::Runtime> js;
	while (WaitForSingleObject(handle(2), INFINITE) == WAIT_OBJECT_0) {
		p->replyGeneration = p->generation;
		p->replyFrame = p->frame;
		if (generation != p->generation) {
			generation = p->generation;
			updates = 0;
			if (p->query) {
				js = std::make_unique<act::Runtime>();
				if (!js->start(script, sizeof(script) - 1))
					return 8;
			}
		}
		LARGE_INTEGER started;
		QueryPerformanceCounter(&started);
		p->started = started.QuadPart;
		if (p->query) {
			uint32_t result = 0;
			if (!js || !js->step(p->alpha, act::Rect::fit(1280, 720), &result))
				return 9;
			p->value = uint8_t(result & 255);
			p->counter = result >> 8;
		} else {
			p->counter = ++updates;
			p->result = p->alpha;
		}
		LARGE_INTEGER evaluated;
		QueryPerformanceCounter(&evaluated);
		p->evaluated = evaluated.QuadPart;
		if (p->fault == act::Fault::Exit)
			return 6;
		if (p->fault == act::Fault::Silent)
			continue;
		if (p->fault != act::Fault::None && WaitForSingleObject(handle(4), INFINITE) != WAIT_OBJECT_0)
			return 7;
		LARGE_INTEGER t;
		QueryPerformanceCounter(&t);
		p->finished = t.QuadPart;
		if (!SetEvent(handle(3)))
			return 4;
	}
	return 5;
}
