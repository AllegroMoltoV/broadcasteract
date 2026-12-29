// SPDX-License-Identifier: GPL-2.0-or-later
#include "music.hpp"
#include <cstdio>

#define CHECK(cond) do { if (!(cond)) { std::fprintf(stderr, "music-test.cpp:%d\n", __LINE__); return 1; } } while (0)
using namespace act;

int main()
{
	Player player;
	player.state.parts = 3;
	auto send = [&](unsigned status, unsigned note, unsigned value) {
		player.dispatch({0, uint8_t(status), uint8_t(note), uint8_t(value), 0}, 48000, 0);
	};
	send(0x90, 69, 127);
	send(0x91, 69, 127);
	send(0xb0, 64, 127);
	send(0x80, 69, 0);
	auto &s = player.synth;
	CHECK(s.count == 2 && s.notes[0].held && !s.notes[1].held);
	send(0xb0, 64, 0);
	CHECK(s.notes[0].released && !s.notes[1].released);
	for (int i=0; i<6; ++i) send(0x91, 69, 127);
	CHECK(s.count == 8);
	s.reserveEffects(3);
	CHECK(s.count == 5 && s.notes[0].key == 197);
	s.reserveEffects(8);
	CHECK(!s.count);

	const int16_t pcm[]{0, 16384, 0, -16384};
	Tone::Wave wav{pcm,1,4,24000,{6,69,0,0}};
	s.sample(69,127,48000,wav,0);
	CHECK(s.next()==0 && s.next()==.03125f && s.next()==.0625f);
	for (int i=0; i<7; ++i) s.next();
	CHECK(!s.count);
	wav.def = {6,0,1,2};
	s.sample(127,127,48000,wav,0);
	for (int i=0; i<500; ++i) {
		CHECK(std::isfinite(s.next()));
		CHECK(s.notes[0].phase >= 1 && s.notes[0].phase < 2);
	}
	MidiEvent invalid[]{{70,144,69,127,0},{50,0,0,0,0}};
	CHECK(!validScore(reinterpret_cast<uint8_t *>(invalid),sizeof invalid));
	invalid[0] = {0,144,255,127,0};
	CHECK(!validScore(reinterpret_cast<uint8_t *>(invalid),sizeof invalid));
	puts("PASS channel, pedal, voice budget, WAV root, interpolation, loop wrap and event validation");
}
