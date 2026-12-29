// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "session.hpp"
#include <vector>
#include <string>
namespace act {
// Strict SMF subset: require a complete EOT per track. Never accept a
// successfully decoded prefix of a malformed track.
struct MidiReader {
	const uint8_t *p, *end;
	bool ok = true;
	unsigned byte()
	{
		if (p == end) { ok = false; return 0; }
		return *p++;
	}
	unsigned big(int n)
	{
		unsigned value = 0;
		while (n--) value = value * 256 + byte();
		return value;
	}
	unsigned delta()
	{
		unsigned value = 0;
		for (int i = 0; i < 4; ++i) {
			auto b = byte();
			value = (value << 7) | (b & 127);
			if (!(b & 128)) return value;
		}
		ok = false;
		return 0;
	}
};
template<class Storage> bool decodeMidi(const std::string &bytes, Asset &a, Storage &bank)
{
	auto first = reinterpret_cast<const uint8_t *>(bytes.data());
	MidiReader f{first, first + bytes.size()};
	if (f.big(4) != 0x4d546864 || f.big(4) != 6) return false;
	auto format = f.big(2), tracks = f.big(2), division = f.big(2);
	if (format > 1 || !tracks || (!format && tracks != 1) || !division || division >= 32768) return false;
	std::vector<MidiEvent> list;
	for (unsigned i = 0; i < tracks; ++i) {
		if (f.big(4) != 0x4d54726b) return false;
		auto size = f.big(4);
		if (!f.ok || size > size_t(f.end - f.p)) return false;
		MidiReader r{f.p, f.p + size};
		f.p += size;
		unsigned status = 0, tick = 0;
		for (;;) {
			auto dt = r.delta();
			if (!r.ok || dt > UINT32_MAX - tick || list.size() >= entryCapacity / sizeof(MidiEvent)) return false;
			tick += dt;
			unsigned b = r.byte();
			if (b == 255) {
				status = 0;
				auto type = r.byte(), n = r.delta();
				if (!r.ok || n > size_t(r.end - r.p)) return false;
				if (type == 47) {
					if (n || r.p != r.end) return false;
					list.push_back({tick,0,0,0,0});
					break;
				}
				if (type == 81) {
					if (n != 3) return false;
					list.push_back({tick,255,r.p[0],r.p[1],r.p[2]});
				}
				r.p += n;
				continue;
			}
			if (b >= 128) {
				if (b >= 240) return false;
				status = b;
				b = r.byte();
			}
			auto kind = status >> 4;
			unsigned c = kind == 12 || kind == 13 ? 0 : r.byte();
			if (!r.ok || !status || b > 127 || c > 127) return false;
			if (kind == 8 || kind == 9 || kind == 12 || (kind == 11 && (b == 64 || b == 120 || b == 123)))
				list.push_back({tick,uint8_t(status),uint8_t(b),uint8_t(c),0});
		}
	}
	if (f.p != f.end) return false;
	std::stable_sort(list.begin(), list.end(), [](auto x, auto y){return x.ms < y.ms;});
	uint64_t units = 0;
	unsigned tempo = 500000, previous = 0, count = 0;
	for (auto e : list) {
		units += uint64_t(e.ms - previous) * tempo;
		previous = e.ms;
		if (units / division / 1000 > UINT32_MAX) return false;
		if (e.status == 255) {
			tempo = e.a * 65536u + e.b * 256u + e.spare;
			if (!tempo) return false;
		} else if (e.status) {
			e.ms = unsigned(units / division / 1000);
			list[count++] = e;
		}
	}
	list[count++] = {unsigned(units / division / 1000),0,0,0,0};
	unsigned n = count * sizeof(MidiEvent);
	if (n > mediaBytes - bank.used || !validScore(reinterpret_cast<uint8_t *>(list.data()), n)) return false;
	a.kind = Kind::Midi;
	a.w = a.h = 1;
	a.retained = a.size = n;
	memcpy(bank.destination(n), list.data(), n);
	return true;
}
} // namespace act
