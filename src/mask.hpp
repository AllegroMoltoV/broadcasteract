// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <emmintrin.h>

namespace act {
constexpr unsigned width = 1920, height = 1080;
constexpr unsigned cols = 320, rows = 180;
using Mask = std::array<uint8_t, cols * rows>;
// The staging texture is RGBA. Shift out RGB before packing so that
// alpha values above 127 survive the signed 32-to-16 bit conversion.
inline void extractAlpha(Mask &mask, const uint8_t *pixels, uint32_t stride)
{
	static_assert(cols % 16 == 0);
	for (unsigned y = 0; y < rows; ++y) {
		const auto *src = pixels + y * stride;
		auto *dst = mask.data() + y * cols;
		for (unsigned x = 0; x < cols; x += 16) {
			auto alpha = [](const uint8_t *p) {
				return _mm_srli_epi32(_mm_loadu_si128(reinterpret_cast<const __m128i *>(p)), 24);
			};
			const auto lo = _mm_packs_epi32(alpha(src), alpha(src + 16));
			const auto hi = _mm_packs_epi32(alpha(src + 32), alpha(src + 48));
			_mm_storeu_si128(reinterpret_cast<__m128i *>(dst + x), _mm_packus_epi16(lo, hi));
			src += 64;
		}
	}
}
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
