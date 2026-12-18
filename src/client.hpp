// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "process.hpp"
#include "session.hpp"
#include <cstring>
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
	std::unique_ptr<Bank> bank;
	using Process::start;
	double elapsedMs() const { return ms(stamp() - sent); }
	bool busy() const { return pending != 0; }
	uint64_t inflight() const { return pending; }
	bool running() const { return active; }

	using Process::failure;
	using Process::failureAt;
	const char *failureReason = "not-submitted";
	const char *detail = "none";
#ifdef ACT_PROBE
	SIZE_T peakBytes() const
	{
		JOBOBJECT_EXTENDED_LIMIT_INFORMATION info{};
		return QueryInformationJobObject(job.h, JobObjectExtendedLimitInformation, &info, sizeof info, nullptr)
			       ? info.PeakJobMemoryUsed
			       : 0;
	}
	using Process::process;
	int64_t waitStart = 0, waitEnd = 0;
	int64_t sendTime() const { return sent; }
	void enableTrace()
	{
		if (packet->traceEnabled)
			return;
		wchar_t delay[8]{};
		GetEnvironmentVariableW(L"ACT_AGE_DELAY", delay, 8);
		packet->traceEnabled = 1;
		packet->delayMs = !wcscmp(delay, L"40") ? 40 : !wcscmp(delay, L"60") ? 60 : 0;
	}
	void snapshot(WorkerMark (&out)[160])
	{
		for (size_t i = 0; i < 160; ++i) {
			auto &m = packet->marks[i];
			auto read = [](int64_t &x) { return InterlockedCompareExchange64(&x, 0, 0); };
			auto &r = out[i];
			r.signalled = read(m.signalled);
			r.signal = read(m.signal);
			r.end = read(m.end);
			r.begin = read(m.begin);
			r.receive = read(m.receive);
			r.frame = read(m.frame);
			r.generation = read(m.generation);
			if (!r.receive)
				break;
		}
	}
#endif
	bool submit(Action a, uint64_t generation, uint64_t frame, const Mask *mask = nullptr, Rect rect = {},
		    std::string_view script = {}, Levels levels = {})
	{
		if (failed || !packet || pending || !frame || !generation)
			return false;
		if (a == Action::Run) {
			if (active || generation != run)
				return false;
		} else if (a == Action::Start || a == Action::Load) {
			if (active || generation <= run || script.empty() || script.size() >= sizeof packet->script)
				return false;
			packet->length = static_cast<uint32_t>(script.size());
			std::memcpy(packet->script, script.data(), script.size());
			updates = 0;
		} else if (!active || generation != run)
			return false;
		if (a == Action::Update) {
			if (!mask)
				return false;
			packet->alpha = *mask;
			packet->levels = levels;
			packet->rect = rect;
		}
		packet->action = action = a;
		packet->generation = run = generation;
		packet->frame = pending = frame;
		sent = stamp();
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
		if (ms(stamp() - sent) >= timeoutMs)
			return abortRun("timeout");
#ifdef ACT_PROBE
		waitStart = stamp();
#endif
		DWORD state = WaitForSingleObject(response.h, 0);
#ifdef ACT_PROBE
		waitEnd = stamp();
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
		if (action == Action::Load) {
			bank.reset(new Bank);
			memcpy(bank.get(), &packet->bank, offsetof(Bank, data));
			if (bank->used > mediaBytes)
				return abortRun("size");
			memcpy(bank->data, packet->bank.data, bank->used);
			if (!bank->valid())
				return abortRun("assets");
		}
		if (!copy.batch.valid(bank.get()) || (action != Action::Update && copy.batch.count))
			return abortRun("commands");
		result = copy;
		updates = copy.updates;
		active = action != Action::Stop && action != Action::Load;
		pending = 0;
		return Poll::Applied;
	}
};
} // namespace act
