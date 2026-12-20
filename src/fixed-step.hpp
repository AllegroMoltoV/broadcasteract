// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cstdint>

namespace act {
struct FixedStep {
	static constexpr uint32_t hz = 30;
	static constexpr double seconds = 1.0 / hz;
	// Three capture intervals at the slower rate plus one game step.
	// Carry the fractional QPC remainder through the last division.
	static constexpr int64_t videoBudget(int64_t frequency, uint32_t num, uint32_t den)
	{
		if (!num || !den)
			return 0;
		if (num >= int64_t(den) * hz)
			return frequency * 4 / hz;
		const auto frames = 3 * frequency * den;
		return frames / num + (frequency + frames % num * hz / num) / hz;
	}
	// OBS frame times are integer multiples of its truncated nanosecond interval.
	// Keep the rate as a fraction to avoid drifting by one frame at 60 fps.
	uint64_t anchor = 0, slot = 0;
	uint32_t numerator = 0, denominator = 0;
	bool due(uint64_t time, uint32_t num, uint32_t den)
	{
		if (!num || !den)
			return false;
		uint64_t interval = 1000000000ULL * den / num;
		if (!interval)
			return false;
		if (num != numerator || den != denominator || time < anchor) {
			numerator = num;
			denominator = den;
			anchor = time;
			slot = 0;
			return true;
		}
		uint64_t frames = (time - anchor + interval / 2) / interval;
		uint64_t target = frames * den * hz / num;
		if (target <= slot)
			return false;
		// Consume even an unsent slot. Never replay it against a later mask.
		slot = target;
		return true;
	}
};
} // namespace act
