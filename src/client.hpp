// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "process.hpp"
#include "addon-files.hpp"
#include "session.hpp"
#include <cstring>
#include <string>
#include <memory>
#include <string_view>
namespace act {
enum class Poll { Idle, Pending, Applied, Failed };
class Client : private Process<Message> {
	uint64_t updates = 0;
	Action action{};
	bool failed = false, active = false;
	static const char *rejection(Failure f)
	{
		switch (f) {
		case Failure::Transform:
			return "draw: balance save/restore and check finite transform limits";
		case Failure::Physics:
			return "physics: check body IDs, parameters and step limits";
		case Failure::Audio:
			return "audio: read the declared input during update";
		case Failure::Zip: return "zip";
		case Failure::Manifest: return "manifest";
		case Failure::Png: return "png";
		case Failure::Wav: return "wav";
		case Failure::Midi: return "midi";
		case Failure::Runtime: return "runtime";
		case Failure::Eval: return "eval";
		case Failure::Start: return "start";
		case Failure::Update: return "update";
		case Failure::Stop: return "stop";
		case Failure::Deadline: return "deadline";
		default: return "unknown";
		}
	}
	Poll abortRun(const char *reason)
	{
		failed = true;
		failureReason = reason;
		dispose();
		return Poll::Failed;
	}

public:
	bool unsupported = false;
	Reply result{};
	ControlEvent control{};
	Archives archives;
	Snapshot initial{};
	SaveState saveState = SaveState::Disabled;
	std::unique_ptr<LocalBank> bank;
	using Process::start;
	int64_t sentAt() const { return sent; }
	int64_t pollStarted = 0;
#ifdef ACT_TRACE
	struct Timing {
		uint64_t generation, update, frame;
		struct Capture {
			int64_t start, drawn, staged, next, mapping, mapped, ready;
		} capture;
		int64_t sent, received, begin, end, signal, signalled;
		struct Check {
			int64_t start, finish;
			DWORD state;
		};
		// Bound storage even if the parent polls repeatedly without a reply.
		static constexpr unsigned capacity = 4;
		Check early[capacity], last;
		unsigned polls;
	};
	Timing current{}, first{}, slowCapture{}, longest{}, latest{};
	void collectTiming()
	{
		if (!current.frame)
			return;
		auto &mark = packet->trace;
		auto read = [](int64_t &v) { return InterlockedCompareExchange64(&v, 0, 0); };
		if (uint64_t(read(mark.frame)) == current.frame && uint64_t(read(mark.generation)) == current.generation &&
		    uint64_t(read(mark.update)) == current.update) {
			current.received = read(mark.received);
			current.begin = read(mark.begin);
			current.end = read(mark.end);
			current.signal = read(mark.signal);
			current.signalled = read(mark.signalled);
		}
		if (!first.frame)
			first = current;
		if (current.capture.start && current.sent - current.capture.start > slowCapture.sent - slowCapture.capture.start)
			slowCapture = current;
		if (current.polls && current.last.start - current.sent > longest.last.start - longest.sent)
			longest = current;
		latest = current;
		current = {};
	}
#endif
	bool busy() const { return pending != 0; }
#ifdef ACT_PROBE
	unsigned delayMs = 0;
#endif
	bool running() const { return active; }

	using Process::failure;
	using Process::failureAt;
	const char *failureReason = "not-submitted";
	const char *detail = "none";
	std::string evalSuffix() const
	{
		if (result.failure != Failure::Eval)
			return {};
		auto e = result.eval;
		std::string s;
		switch (e.kind) {
		case ErrorKind::Syntax: s = " SyntaxError"; break;
		case ErrorKind::Reference: s = " ReferenceError"; break;
		case ErrorKind::Type: s = " TypeError"; break;
		case ErrorKind::Range: s = " RangeError"; break;
		case ErrorKind::Plain: s = " Error"; break;
		default: return {};
		}
		if (e.line && e.line <= entryCapacity + 1) {
			s += " main.js:" + std::to_string(e.line);
			if (e.column && e.column <= entryCapacity + 1)
				s += ":" + std::to_string(e.column);
		}
		return s;
	}
#ifdef ACT_PROBE
	bool awaitingArchive() const { return InterlockedCompareExchange(&packet->transfer, 0, 0) == 1; }
	SIZE_T peakBytes() const
	{
		JOBOBJECT_EXTENDED_LIMIT_INFORMATION info{};
		return QueryInformationJobObject(job.h, JobObjectExtendedLimitInformation, &info, sizeof info, nullptr)
			       ? info.PeakJobMemoryUsed
			       : 0;
	}
	using Process::process;
#endif
	bool submit(Action a, uint64_t generation, uint64_t frame, const Mask *mask = nullptr, Rect rect = {},
		    std::string_view script = {}, Levels levels = {})
	{
		if (failed || !packet || pending || !frame || !generation)
			return false;
		if (a == Action::Run) {
			if (active || generation != run)
				return false;
			packet->initial = initial;
		} else if (a == Action::Start || a == Action::Load) {
			if (active || generation <= run || script.empty() || script.size() >= sizeof packet->script)
				return false;
			if (a == Action::Load) archives.serve(packet);
			packet->length = static_cast<uint32_t>(script.size());
			std::memcpy(packet->script, script.data(), script.size());
			updates = 0;
		} else if (!active || generation != run)
			return false;
		if (a == Action::Update) {
			if (!mask)
				return false;
#ifdef ACT_PROBE
			packet->delayMs = delayMs;
#endif
			packet->alpha = *mask;
			packet->levels = levels;
			packet->control = control;
			control = {};
			packet->rect = rect;
		}
#ifdef ACT_TRACE
		collectTiming();
#endif
		packet->saveState = saveState;
		packet->action = action = a;
		packet->generation = run = generation;
		packet->frame = pending = frame;
		sent = stamp();
#ifdef ACT_TRACE
		if (a == Action::Update) {
			current.generation = generation;
			current.update = updates + 1;
			current.frame = frame;
			current.sent = sent;
		}
#endif
		if (!SetEvent(request.h)) {
			abortRun("signal");
			return false;
		}
		return true;
	}
	Poll poll(double timeoutMs)
	{
		if (failed)
			return Poll::Failed;
		if (!pending)
			return Poll::Idle;
		pollStarted = stamp();
		if (ms(pollStarted - sent) >= timeoutMs)
			return abortRun("timeout");
		DWORD state = WaitForSingleObject(response.h, 0);
#ifdef ACT_TRACE
		if (current.frame) {
			current.last = {pollStarted, stamp(), state};
			if (current.polls < Timing::capacity)
				current.early[current.polls] = current.last;
			++current.polls;
		}
#endif
		if (state == WAIT_TIMEOUT && !exited())
			return Poll::Pending;
		if (state != WAIT_OBJECT_0)
			return abortRun(state == WAIT_TIMEOUT ? "worker-exited" : "wait");
		const Reply copy = packet->reply;
		if (!matches(copy))
			return abortRun("identity");
		unsupported = action == Action::Load && copy.unsupported == 1;
		if (!copy.ok) {
			detail = rejection(copy.failure);
			result = copy;
			return abortRun("rejected");
		}
		if (copy.ok != 1 || copy.updates != updates + (action == Action::Update))
			return abortRun("counter");
		if (action == Action::Load &&
		    (!copy.w || !copy.h || copy.w > maxDimension || copy.h > maxDimension || copy.manual > 1 ||
		     !memchr(copy.audioId, 0, sizeof copy.audioId) || !memchr(copy.id, 0, sizeof copy.id)))
			return abortRun("metadata");
		if (action == Action::Load || (action == Action::Update && copy.mediaChanged)) {
			if (!bank)
				bank.reset(new (std::nothrow) LocalBank);
			if (!bank || !bank->copyFrom(packet->bank))
				return abortRun("assets");
		}
		if (action == Action::Load && !memchr(copy.gameId, 0, sizeof copy.gameId))
			return abortRun("game-id");
		if (copy.save.length &&
		    (action != Action::Update || copy.save.length > saveBytes ||
		     memchr(copy.save.bytes, 0, copy.save.length) ||
		     !MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, copy.save.bytes, int(copy.save.length), nullptr, 0)))
			return abortRun("save");
		if (!copy.panel.valid() || (action != Action::Update && copy.panel.count))
			return abortRun("dock");
		if (!copy.batch.valid(bank.get()) || (action != Action::Update &&
		    (copy.batch.count || copy.batch.music.commands || copy.batch.music.action)))
			return abortRun("commands");
		result = copy;
		updates = copy.updates;
		active = action != Action::Stop && action != Action::Load;
		pending = 0;
		return Poll::Applied;
	}
};
} // namespace act
