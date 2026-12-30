// SPDX-License-Identifier: GPL-2.0-or-later
#include "music.hpp"
#include <cstdio>

#define CHECK(cond) do { if (!(cond)) { std::fprintf(stderr, "music-test.cpp:%d\n", __LINE__); return 1; } } while (0)
using namespace act;

int main()
{
	Player player;
	Batch packet{};
	packet.bgm = {1, 0.5f};
	packet.se = {127, 0};
	CHECK(packet.valid(nullptr));
	packet.se.commands++;
	CHECK(!packet.valid(nullptr));
	packet.se = {};
	for (auto bad : {VolumeChange{1,NAN}, VolumeChange{1,1.1f}, VolumeChange{0,1}, VolumeChange{1,-1}}) {
		packet.bgm = bad;
		CHECK(!packet.valid(nullptr));
	}
	Player reference, muted;
	for (auto p : {&reference, &muted}) {
		p->events.reset(new MidiEvent[2]{{0,144,69,127,0},{1000,0,0,0,0}});
		p->playing = true;
		p->state.parts = 1;
		p->state.volume = .5f;
	}
	for (float gain : {1.f, 0.f, .25f, 1.f}) {
		float a[256]{}, b[256]{}, c[256]{}, d[256]{};
		CHECK(reference.mix(a,b,256,48000,0));
		CHECK(muted.mix(c,d,256,48000,0,nullptr,gain));
		CHECK(reference.clock == muted.clock && a[32] != 0);
		for (int i=0;i<256;++i) CHECK(c[i]==a[i]*gain && d[i]==b[i]*gain);
	}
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
