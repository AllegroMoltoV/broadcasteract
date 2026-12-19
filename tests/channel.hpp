// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "packet.hpp"
#include "process.hpp"
namespace act {
struct Trace {
	uint64_t run, frame;
	int64_t captured;
	int offset;
	int64_t video;
	int64_t ready = 0, sent = 0, evaluated = 0, finished = 0, received = 0, shown = 0;
	uint64_t at = 0, displayed = 0;
	unsigned state = 0;
	int value = -1;
	const char *end = "tail";
	double map = 0, js = -1;
};
struct Channel : Process<Packet, true> {
	bool probe = false, halted = false;
	int offset = 0;
	int64_t video = 0;
	Fault next = Fault::None, active = Fault::None;
	unsigned applied = 0;
	uint64_t appliedRun = 0;
	std::vector<Trace> history;
	Trace *find(uint64_t id)
	{
		if (history.empty() || id < history.front().frame)
			return nullptr;
		auto i = id - history.front().frame;
		if (i < history.size() && history[i].frame == id)
			return &history[i];
		for (auto &r : history)
			if (r.frame == id)
				return &r;
		return nullptr;
	}
	void capture(uint64_t generation, uint64_t id, int64_t stamp)
	{
		if (probe)
			history.push_back({generation, id, stamp, offset, video});
	}
	void fail(const char *reason, uint64_t tick)
	{
		if (auto r = find(pending)) {
			r->end = reason;
			r->at = tick;
		}
		pending = 0;
		halted = true;
	}
	bool send(uint64_t generation, uint64_t frame, const Mask &alpha)
	{
		auto r = find(frame);
		if (pending) {
			if (r)
				r->end = "busy";
			return false;
		}
		packet->generation = run = generation;
		packet->frame = pending = frame;
		packet->alpha = alpha;
		packet->fault = active = next;
		next = Fault::None;
		packet->query = probe;
		sent = stamp();
		if (r) {
			r->sent = sent;
			r->end = "pending";
		}
		return SetEvent(request.h) != 0;
	}
	// The original mask transport probe has its own four-frame protocol.
	static bool expired(uint64_t tick, uint64_t frame) { return tick - frame >= 4; }
	bool read(Packet &out, uint64_t tick)
	{
		if (!pending)
			return false;
		auto age = tick - pending;
		if ((active == Fault::Late3 && age == 2) || (active == Fault::Late4 && age == 3)) {
			SetEvent(gate.h);
			return false;
		}
		if (WaitForSingleObject(response.h, 0) != WAIT_OBJECT_0) {
			if (exited())
				fail("exit", tick);
			else if (expired(tick, pending))
				fail("timeout", tick);
			return false;
		}
		out = *packet;
		if (!matches(out)) {
			fail("invalid", tick);
			return false;
		}
		if (auto r = find(pending)) {
			r->received = stamp();
			r->finished = out.finished;
			r->evaluated = out.evaluated;
			r->js = ms(out.evaluated - out.started);
			r->at = tick;
			r->state = out.counter;
			r->value = out.value;
			r->end = "stale";
		}
		pending = 0;
		return true;
	}
};
} // namespace act
