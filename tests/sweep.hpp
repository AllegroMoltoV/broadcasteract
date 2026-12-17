// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "game.hpp"
#include <fstream>
#include <vector>
#include <cmath>
namespace act {
struct Sweep {
	static constexpr int w = 1280, h = 720;
	static constexpr int steps = 32;
	gs_texture_t *texture = nullptr;
	bool moving = false;
	int offset = 0;
	int64_t origin = 0;
	struct Observation {
		int d;
		int64_t time;
		bool moving;
		Mask mask;
	};
	std::vector<Observation> seen;
	static uint8_t alpha(int x, int y)
	{
		if (x >= 160 && x < 480 && y >= 104 && y < 264)
			return 255;
		if (y >= 120 && y < 360 && x + y >= 1000 && x + y < 1002)
			return 255;
		if (y >= 440 && y < 540 && x >= 640 && x < 704)
			return x < 672 ? 127 : 128;
		return 0;
	}
	void create()
	{
		std::vector<uint32_t> data(w * h);
		for (int y = 0; y < h; ++y)
			for (int x = 0; x < w; ++x)
				data[y * w + x] = 0x01010101u * alpha(x, y);
		auto p = reinterpret_cast<const uint8_t *>(data.data());
		obs_enter_graphics();
		texture = gs_texture_create(w, h, GS_RGBA, 1, &p, 0);
		obs_leave_graphics();
		seen.reserve(512);
	}
	void release()
	{
		obs_enter_graphics();
		gs_texture_destroy(texture);
		obs_leave_graphics();
	}
	void render(Channel &ch)
	{
		int64_t now = obs_get_video_frame_time();
		if (!origin)
			origin = now;
		ch.video = moving ? now - origin : -1;
		if (moving)
			offset = int(std::llround(ch.video * 30.e-9)) % steps;
		ch.offset = offset;
		if (offset < 0)
			return;
		gs_blend_state_push();
		gs_blend_function(GS_BLEND_ONE, GS_BLEND_ZERO);
		draw(texture, {float(offset), float(offset), float(w), float(h)});
		gs_blend_state_pop();
	}
	static bool compare(const Observation &o, std::ostream &out)
	{
		int d = o.d, errors = 0, fp[3]{}, fn[3]{};
		auto &m = o.mask;
		auto truth = [d](int x, int y) -> uint8_t {
			return d < 0 ? 0 : alpha(x - d, y - d);
		};
		auto at = [&](int x, int y) {
			return m[(y * rows / h) * cols + x * cols / w];
		};
		for (unsigned j = 0; j < rows; ++j)
			for (unsigned i = 0; i < cols; ++i)
				errors += m[j * cols + i] !=
					  truth((2 * i + 1) * w / (2 * cols), (2 * j + 1) * h / (2 * rows));
		for (int y = 0; y < h; ++y)
			for (int x = 0; x < w; ++x) {
				bool expected = truth(x, y) >= 128, actual = at(x, y) >= 128;
				int kind = x < 560 ? 0 : y < 412 ? 1 : 2;
				fp[kind] += actual && !expected;
				fn[kind] += expected && !actual;
			}
		int edge = 0;
		if (d >= 0) {
			int left = w, right = 0, top = h, bottom = 0;
			for (int x = 0; x < 560; x++)
				if (at(x, 180) >= 128) {
					left = std::min(x, left);
					right = x + 1;
				}
			for (int y = 0; y < h; y++)
				if (at(300, y) >= 128) {
					top = std::min(y, top);
					bottom = y + 1;
				}
			edge = std::max({std::abs(left - 160 - d), std::abs(right - 480 - d), std::abs(top - 104 - d),
					 std::abs(bottom - 264 - d)});
		}
		out << o.moving << ',' << d << ',' << o.time << ',' << errors << ',' << edge * 1.5;
		for (int i = 0; i < 3; i++)
			out << ',' << fp[i] << ',' << fn[i];
		for (auto [x, y] : {std::pair{172, 180}, std::pair{810, 216}, std::pair{684, 480}})
			out << ',' << int(truth(x, y)) << ',' << int(at(x, y));
		out << '\n';
		return errors == 0 && (d >= 0 || !(fp[0] + fp[1] + fp[2]));
	}
	bool finish(std::ostream &out)
	{
		out << "moving,offset,video_ns,center,edge_px,rect_fp,rect_fn,thin_fp,thin_fn,semi_fp,semi_fn,rect_ref,rect_mask,thin_ref,thin_mask,semi_ref,semi_mask\n";
		const Mask *still[steps]{};
		bool ok = true, empty = false;
		unsigned count[steps]{};
		for (auto &o : seen) {
			if (o.d < 0)
				empty = true;
			else if (o.moving) {
				++count[o.d];
				if (!still[o.d] || *still[o.d] != o.mask)
					ok = false;
			} else
				still[o.d] = &o.mask;
			if (!compare(o, out))
				ok = false;
		}
		for (int i = 0; i < steps; ++i)
			if (!still[i] || !count[i])
				ok = false;
		return ok && empty && out.good();
	}
};
} // namespace act
