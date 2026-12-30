// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cstdint>
#include <cmath>
#include <cstring>
namespace act {
struct MidiEvent {
	uint32_t ms;
	uint8_t status, a, b, spare;
};
// Limit work in each rolling game update, including zero-delta runs.
inline bool validScore(const uint8_t *bytes, unsigned size)
{
	if (!size || size % sizeof(MidiEvent))
		return false;
	uint32_t last = 0;
	bool note = false;
	for (unsigned i = 0; i < size; i += sizeof(MidiEvent)) {
		MidiEvent e;
		memcpy(&e, bytes + i, sizeof e);
		if (e.ms < last || e.a > 127 || e.b > 127)
			return false;
		if (i >= maxOps * sizeof e) {
			MidiEvent earlier;
			memcpy(&earlier, bytes + i - maxOps * sizeof e, sizeof e);
			if (e.ms - earlier.ms < 34)
				return false;
		}
		last = e.ms;
		if (i + sizeof e == size)
			return !e.status && last >= 34 && note;
		switch (e.status >> 4) {
		case 9: note |= e.b != 0; break;
		case 8: case 11: case 12: break;
		default: return false;
		}
	}
	return false;
}
struct Instrument {
	unsigned slot, root, begin, end;
};
struct Fade {
	float target, seconds;
	bool valid() const
	{
		return target >= 0 && target <= 1 && seconds >= 0 && std::isfinite(seconds);
	}
};
struct Music {
	enum { Keep, Play, Stop };
	unsigned commands, action, song, loop, parts, changes;
	float volume;
	Instrument tones[16];
	unsigned fading;
	Fade fades[16];
};
} // namespace act
