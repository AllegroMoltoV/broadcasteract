// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "mask.hpp"
namespace act {
enum class Fault : unsigned { None, Late3, Late4, Silent, Exit };
struct Packet {
	uint64_t generation, frame;
	Mask alpha;
	Fault fault;
	bool query;
	uint32_t counter;
	uint8_t value;
	int64_t evaluated;
	int64_t started;
	uint64_t replyGeneration, replyFrame;
	Mask result;
	int64_t finished;
};
} // namespace act
