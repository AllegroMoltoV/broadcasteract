// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "session.hpp"
#include <cmath>

namespace act {
// Advance once per output frame, independent of the number of notes on a channel.
struct Ramp {
	float value = 1, target = 1;
	double from = 1, elapsed = 0, duration = 0;
	void set(Fade f)
	{
		from = value;
		target = f.target;
		elapsed = 0;
		duration = f.seconds;
		if (!duration) value = target;
	}
	void step(double dt)
	{
		if (!duration) return;
		elapsed += dt;
		if (elapsed + dt * .5 >= duration) {
			duration = 0;
			value = target;
		} else {
			value = float(from + (target-from)*(elapsed/duration));
		}
	}
};
// The mixer supplies the number of slots already used by effects.
struct Tone {
	enum class Color { Soft = 0, Bass = 1, Lead = 2, Pad = 3, Grain = 4 };
	struct Wave {
		const int16_t *pcm;
		unsigned channels, frames, rate;
		Instrument def;
	};
	struct Note {
		double phase, step;
		float gain, attack, decay, edge, fall;
		int key;
		float rise, tail;
		bool released;
		bool square = false;
		bool held = false;
		const Wave *wave = nullptr;
		uint32_t noise = 0;
		float low = 0, high = 0, lowPole = 0, highPole = 0, bend = 0, pitch = 1;
	};
	Note notes[maxVoices]{};
	Ramp parts[16];
	unsigned count = 0;

	void reserveEffects(unsigned effects)
	{
		const unsigned keep = maxVoices - (std::min)(effects, maxVoices);
		while (count > keep) {
			unsigned victim = 0;
			for (unsigned i = 0; i < count; ++i)
				if (notes[i].released) {
					victim = i;
					break;
				}
			for (unsigned i = victim + 1; i < count; ++i)
				notes[i - 1] = notes[i];
			--count;
		}
	}

	void start(unsigned key, unsigned velocity, unsigned rate, Color color, unsigned effects, int channel = 0)
	{
		if (key > 127 || !velocity || velocity > 127 || rate < 8000 || effects >= maxVoices)
			return;
		struct Patch { float gain, edge; double rise, decay, fall, tail; };
		constexpr Patch patches[] = {
			{.055f, .18f, .009, .82, .24, .039},
			{.060f, .38f, .006, 1.15, .18, .035},
			{.046f, .58f, .004, 1.4, .55, .042},
			{.034f, .26f, .17, 4.8, 1.6, .135},
			{.044f, 1.f, .0008, .111, .029, .024},
		};
		if (unsigned(color) >= sizeof(patches) / sizeof(Patch))
			return;
		const auto &patch = patches[unsigned(color)];
		const double step = 440.0 * std::exp2((int(key) - 69) / 12.0) / rate;
		if (step >= .5)
			return;
		reserveEffects(effects + 1);
		const float level = velocity / 127.f;
		auto pole = [rate](double seconds) { return float(std::exp(-1.0 / (rate * seconds))); };
		notes[count++] = {0, step, patch.gain * level, 1.f, pole(patch.decay), patch.edge,
				  pole(patch.fall), int(key) + channel * 128, pole(patch.rise), pole(patch.tail), false};
		notes[count - 1].square = color == Color::Lead;
		if (color == Color::Grain) {
			auto &n = notes[count - 1];
			n.noise = 0x732fa451u;
			n.step = 188.0 / rate;
			n.lowPole = pole(1. / (6.283185307179586 * 1050));
			n.highPole = pole(1. / (6.283185307179586 * 8400));
			n.bend = pole(.014);
		}
	}

	void release(int key)
	{
		for (unsigned i = 0; i < count; ++i)
			if (notes[i].key == key) {
				notes[i].released = true;
				notes[i].decay = notes[i].tail;
			}
	}

	void sample(int key, unsigned velocity, unsigned rate, const Wave &wave, unsigned effects)
	{
		if (effects >= maxVoices) return;
		reserveEffects(effects + 1);
		auto &n = notes[count++];
		n = {};
		n.key = key;
		n.wave = &wave;
		n.step = (double(wave.rate) / rate) * std::exp2(((key % 128) - int(wave.def.root)) / 12.);
		n.gain = (velocity / 127.f) / 8.f;
		n.decay = 1;
		n.tail = float(std::exp(-1. / (.039 * rate)));
	}

	float next()
	{
		float sum = 0;
		for (unsigned i = 0; i < count;) {
			auto &n = notes[i];
			if (n.gain < .000002f) {
				for (unsigned j = i + 1; j < count; ++j)
					notes[j - 1] = notes[j];
				--count;
				continue;
			}
			if (n.wave) {
				const auto &w = *n.wave;
				unsigned end = w.def.end ? w.def.end : w.frames;
				unsigned pos = unsigned(n.phase);
				unsigned nextPos = pos+1 < end ? pos+1 : w.def.end ? w.def.begin : pos;
				auto at = [&](unsigned frame) {
					auto p = w.pcm + frame * w.channels;
					return (p[0] + p[w.channels-1]) / 65536.f;
				};
				sum += n.gain * (at(pos) + float(n.phase - pos) * (at(nextPos) - at(pos))) * parts[n.key/128].value;
				n.phase += n.step;
				if (n.phase >= end) {
					if (w.def.end)
						n.phase = w.def.begin + std::fmod(n.phase - end, double(end - w.def.begin));
					else
						n.gain = 0;
				}
				n.gain *= n.decay;
				++i;
				continue;
			}
			const double p = 6.283185307179586 * n.phase;
			double sample = std::sin(p);
			double step = n.step;
			if (n.square) {
				// Roll off upper harmonics and leave room below Nyquist.
				for (int h = 3; h <= 15 && h * step < .47; h += 2) {
					const double tilt = std::exp(-.005 * (h * h - 1));
					sample += tilt * std::sin(h * p) / h;
				}
				sample *= 1.02;
			} else if (n.noise) {
				// A repeatable burst, filtered independently of the drum head.
				n.noise ^= n.noise << 13;
				n.noise ^= n.noise >> 17;
				n.noise ^= n.noise << 5;
				const float white = float(n.noise >> 8) / 8388608.f - 1.f;
				n.high += (1 - n.highPole) * (white - n.high);
				n.low += (1 - n.lowPole) * (n.high - n.low);
				const float band = n.high - n.low;
				const float wire = band / (.32f + std::abs(band));
				sample = 1.25 * wire + .28 * n.edge * sample;
				step *= 1 + .85 * n.pitch;
				n.pitch *= n.bend;
			} else if (n.step * 2 < .5)
				sample += n.edge * std::sin(2 * p);
			if (!n.square && !n.noise && n.step * 3 < .5)
				sample += .48 * n.edge * std::sin(3 * p);
			sum += float(sample * n.gain * (1 - n.attack)) * parts[n.key/128].value;
			n.phase += step;
			if (n.phase >= 1)
				n.phase -= 1;
			n.gain *= n.decay;
			n.attack *= n.rise;
			n.edge *= n.fall;
			++i;
		}
		return sum;
	}
};
} // namespace act
