// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "process.hpp"
#include "fixed-step.hpp"
#include <obs-module.h>
#include <algorithm>

namespace act {
struct TextTrace {
	enum Stage { Start, Measured, Drawn, Locked, Uploaded, Unlocked, Released, Count };
	struct Sample {
		int64_t time, cpu;
	};
	Sample samples[Count]{};
	bool pixels = false;
	bool score = false;
	static void calibrate()
	{
		auto start = stamp();
		for (int i = 0; i < 1024; ++i)
			sample();
		blog(LOG_INFO, "Broadcasteract sampling hz=%lld mean_us=%.4f", clockHz(), ms(stamp() - start) * 1000 / 1024);
	}

	static Sample sample()
	{
		FILETIME created, exited, kernel, user;
		auto ticks = [](FILETIME t) { return (int64_t(t.dwHighDateTime) << 32) | t.dwLowDateTime; };
		bool ok = GetThreadTimes(GetCurrentThread(), &created, &exited, &kernel, &user);
		return {stamp(), ok ? ticks(kernel) + ticks(user) : -1};
	}
	void mark(Stage stage) { samples[stage] = sample(); }
	void report(uint64_t session, const char *mode) const
	{
		const char *names[] = {"start", "measure", "draw", "lock", "upload", "unlock", "release"};
		auto last = samples[Start];
		for (int i = Measured; i < Count; ++i) {
			auto s = samples[i];
			if (!s.time)
				continue;
			blog(LOG_INFO, "Broadcasteract fontstage session=%llu mode=%s part=%s wall_ms=%.4f cpu_100ns=%lld",
			     session, mode, names[i], ms(s.time - last.time), s.cpu < 0 || last.cpu < 0 ? -1 : s.cpu - last.cpu);
			last = s;
		}
	}
};

// Observe only. The game never consults these counters to choose a frame.
struct SendTrace {
	struct Policy {
		unsigned skipped = 0, committed = 0, consecutive = 0, longest = 0, changed = 0;
		bool skip = false;
		void observe(int64_t before, int64_t sent, int64_t limit)
		{
			skip = before > limit;
			changed += skip != (sent > limit);
			skipped += skip;
			consecutive = skip ? consecutive + 1 : 0;
			longest = (std::max)(longest, consecutive);
		}
	};
	Policy frame, both;
	unsigned sentCount = 0, confirmed = 0, hits = 0, generated = 0;
	int64_t first = 0, maxAge = 0, maxGap = 0;
	void observe(int64_t before, int64_t sent, int64_t budget, int64_t interval)
	{
		++sentCount;
		maxGap = (std::max)(maxGap, sent - before);
		frame.observe(before, sent, budget - interval);
		both.observe(before, sent, budget - interval - clockHz() / FixedStep::hz);
	}
	void commit(int64_t age)
	{
		if (!confirmed++)
			first = age;
		maxAge = (std::max)(maxAge, age);
		frame.committed += frame.skip;
		both.committed += both.skip;
	}
	void report(uint64_t session) const
	{
		if (!sentCount)
			return;
		blog(LOG_INFO, "Broadcasteract freshness session=%llu sent=%u confirmed=%u first_ms=%.4f max_ms=%.4f"
		     " max_gap_ms=%.4f hits=%u generated=%u", session, sentCount, confirmed, ms(first), ms(maxAge),
		     ms(maxGap), hits, generated);
		for (auto p : {&frame, &both})
			blog(LOG_INFO, "Broadcasteract reserve session=%llu mode=%s skip=%u committed=%u streak=%u"
			     " changed=%u last=%d", session, p == &frame ? "F" : "FG", p->skipped, p->committed,
			     p->longest, p->changed, int(p->skip));
	}
};
} // namespace act
