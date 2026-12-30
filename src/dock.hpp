// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "dock-wire.hpp"
#include <memory>
#include <mutex>
#include <atomic>
#include <string>

namespace act
{
// Qt reads a copy. Neither the game nor its OBS source is retained by the dock.
class DockPort
{
	std::mutex lock;
	Panel panel{};
	uint64_t revision = 0;
	ControlEvent pending{};

	bool sent = false;
	std::string notice;

      public:
	enum class Command { None, Start, Stop, Reload };
	std::atomic<Command> command{Command::None};
	std::atomic<unsigned> status{6};
	std::atomic<int> bgmPercent{100}, sePercent{100};
	std::atomic<bool> loadFailed{false};
	std::atomic<bool> audioUnassigned{false};
	template <typename Translate> std::string statusText(unsigned state, Translate tr) const
	{
		const char *keys[] = {"Stopped", "Ready", "Playing", "RuntimeError",
				      "Missing", "Loading", "Choose", "WrongExtension"};
		if (loadFailed || state >= 8)
			return tr("LoadError");
		const bool missing = audioUnassigned;
		if (missing && state == 4)
			return tr("MissingBoth");
		std::string text = tr(keys[state]);
		if (missing && state <= 2)
			text += std::string("\n") + tr("MissingAudio");
		return text;
	}
	std::atomic<bool> savingFailed{false};
	void warn(std::string text)
	{
		std::lock_guard guard(lock);
		notice = std::move(text);
	}
	std::string warning()
	{
		std::lock_guard guard(lock);
		return notice;
	}
	bool waiting()
	{
		std::lock_guard guard(lock);
		return sent || pending.id[0];
	}
	bool request(Command cmd)
	{
		if (cmd == Command::Stop) {
			auto last = command.exchange(cmd);
			return last != cmd;
		}
		Command expected = Command::None;
		return command.compare_exchange_strong(expected, cmd);
	}
	void publish(const Panel &next)
	{
		std::lock_guard guard(lock);
		sent = false;
		if (!panel.samePage(next)) {
			pending = {};
			++revision;
		}
		panel = next;
	}
	uint64_t snapshot(Panel &dest)
	{
		std::lock_guard guard(lock);
		dest = panel;
		return revision;
	}
	bool send(uint64_t page, unsigned row, double value)
	{
		std::lock_guard guard(lock);
		if (sent || revision != page || row >= panel.count || !(value >= 0 && value <= 1))
			return false;
		auto &item = panel.items[row];
		if (!item.interactive())
			return false;
		if (pending.id[0] && (item.type == ControlType::Button || std::strcmp(pending.id, item.field.id)))
			return false;
		pending = item.field;
		pending.value = value;
		return true;
	}
	ControlEvent take()
	{
		std::lock_guard guard(lock);
		auto result = pending;
		sent |= result.id[0] != 0;
		pending = {};
		return result;
	}
};

std::shared_ptr<DockPort> connectDock(const char *uuid);
void installDock();
} // namespace act
