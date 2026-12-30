// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "tone.hpp"
#include <mutex>
namespace act {
struct Player {
	// One private snapshot per distinct sample. Bank compaction can move any
	// bundle while the audio thread still uses the previous update.
	std::unique_ptr<int16_t[]> samples[maxAssets];
	std::unique_ptr<MidiEvent[]> events;
	Tone synth;
	Tone::Wave instruments[16]{};
	Music state{};
	float gameGain = 1;
	unsigned program[16]{};
	bool pedal[16]{};
	uint64_t clock = 0;
	unsigned index = 0;
	bool playing = false;
	std::mutex lock;

	void reset()
	{
		playing = false;
		synth.count = 0;
		for (auto &part : synth.parts) part = {};
		index = 0;
		clock = 0;
		events.reset();
		for (auto &p : samples) p.reset();
	}
	void rewind()
	{
		synth.count = index = 0;
		for (auto &p : program) p = 0;
		for (auto &p : pedal) p = false;
	}
	bool apply(const Music &m, const LocalBank &bank, VolumeChange gain = {})
	{
		if (!m.action && !m.commands && !gain.commands) return true;
		std::lock_guard<std::mutex> guard(lock);
		// Publish a new song and its initial gain together, even when starting muted.
		if (gain.commands) gameGain = gain.value;
		if (m.action) reset();
		if (m.action == Music::Play) {
			const auto &a = bank.items[m.song];
			events.reset(new (std::nothrow) MidiEvent[a.size / sizeof(MidiEvent)]);
			if (!events) return false;
			memcpy(events.get(), bank.data.get()+a.offset, a.size);
			for (unsigned i = 0; i < 16; ++i) {
				auto t = m.tones[i];
				if (t.slot < 6) continue;
				unsigned slot = t.slot - 6;
				auto wav = bank.items[slot];
				auto &pcm = samples[slot];
				if (!pcm) {
					pcm.reset(new (std::nothrow) int16_t[wav.size/2]);
					if (!pcm) return false;
					memcpy(pcm.get(), bank.data.get()+wav.offset, wav.size);
				}
				instruments[i] = {pcm.get(), wav.h, wav.size/(wav.h*2), wav.w, t};
			}
			state = m;
			rewind();
			playing = true;
		} else if (playing) {
			if (m.volume >= 0) state.volume = m.volume;
			for (unsigned i=0; i<16; ++i)
				if ((m.changes & ~m.parts) & (1u << i)) silence(i);
			state.parts = (state.parts & ~m.changes) | (m.parts & m.changes);
		}
		if (playing && m.fading)
			for (unsigned i=0; i<16; ++i)
				if (m.fading & (1u<<i)) synth.parts[i].set(m.fades[i]);
		return true;
	}

	void silence(unsigned ch)
	{
		pedal[ch] = false;
		for (unsigned i=0; i<synth.count; ++i)
			if (unsigned(synth.notes[i].key / 128) == ch)
				synth.release(synth.notes[i].key);
	}
	void dispatch(MidiEvent e, unsigned rate, unsigned effects)
	{
		unsigned ch = e.status & 15;
		int key = int(ch * 128 + e.a);
		switch (e.status >> 4) {
		case 12: program[ch] = e.a; return;
		case 11:
			if (e.a != 64) { silence(ch); return; }
			pedal[ch] = e.b >= 64;
			if (!pedal[ch])
				for (unsigned i=0; i<synth.count; ++i) {
					auto &n = synth.notes[i];
					if (unsigned(n.key / 128) == ch && n.held) synth.release(n.key);
				}
			return;
		}
		if (!(state.parts & (1u << ch))) return;
		if ((e.status >> 4) == 8 || !e.b) {
			if (!pedal[ch]) synth.release(key);
			else for (unsigned i=0; i<synth.count; ++i)
				if (synth.notes[i].key == key) synth.notes[i].held = true;
			return;
		}
		auto id = state.tones[ch].slot;
		if (id >= 6) {
			synth.sample(key, e.b, rate, instruments[ch], effects);
			return;
		}
		auto patch = program[ch];
		auto color = id ? Tone::Color(id-1) : ch == 9 ? Tone::Color::Grain :
			patch == 33 ? Tone::Color::Bass : patch == 89 ? Tone::Color::Pad :
			patch == 80 ? Tone::Color::Lead : Tone::Color::Soft;
		synth.start(e.a,e.b,rate,color,effects,int(ch));
	}

	bool mix(float *left, float *right, unsigned frames, unsigned rate, unsigned effects, unsigned *high=nullptr,
	         float gain=1)
	{
		std::unique_lock<std::mutex> guard(lock, std::try_to_lock);
		if(high && !guard) *high=UINT_MAX;
		if (!guard || !playing || rate < 8000) return false;
		synth.reserveEffects(effects);
		if(high) *high=synth.count;
		for (unsigned i=0; i<frames; ++i) {
			while (uint64_t(events[index].ms) * rate <= clock) {
				auto e = events[index++];
				if (!e.status) {
					if (!state.loop) {
						playing = false;
						synth.count = 0;
						return true;
					}
					clock -= uint64_t(e.ms) * rate;
					rewind();
				} else {
					dispatch(e, rate, effects);
					if(high && synth.count>*high) *high=synth.count;
				}
			}
			float v = synth.next() * state.volume * gameGain * gain;
			for (auto &part : synth.parts) part.step(1.0/rate);
			left[i] = std::clamp(left[i]+v,-1.f,1.f);
			right[i] = std::clamp(right[i]+v,-1.f,1.f);
			clock += 1000;
		}
		return true;
	}
};
} // namespace act
