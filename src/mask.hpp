// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <algorithm>
#include <array>
#include <cstdint>

namespace act {
constexpr unsigned width = 1920, height = 1080;
constexpr unsigned cols = 320, rows = 180;
using Mask = std::array<uint8_t, cols * rows>;
struct Rect {
	float x, y, w, h;
	static Rect fit(unsigned a, unsigned b, unsigned width = act::width, unsigned height = act::height)
	{
		float s = std::min(float(width) / a, float(height) / b);
		return {(width - a * s) * .5f, (height - b * s) * .5f, a * s, b * s};
	}
	uint8_t at(const Mask &m, float px, float py) const
	{
		if (!(px >= x && py >= y && px < x + w && py < y + h))
			return 0;
		auto i = std::min(cols - 1, unsigned((px - x) * cols / w));
		auto j = std::min(rows - 1, unsigned((py - y) * rows / h));
		return m[j * cols + i];
	}
};
} // namespace act
