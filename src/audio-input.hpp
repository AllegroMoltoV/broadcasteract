// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "session.hpp"
#include <obs.hpp>
#include <atomic>
#include <memory>
#include <string>
#include <cmath>

namespace act
{
inline bool validAudio(obs_source_t *owner, obs_source_t *s)
{
	if (!s || s == owner || obs_source_removed(s) || obs_source_get_type(s) != OBS_SOURCE_TYPE_INPUT ||
	    !strcmp(obs_source_get_unversioned_id(s), "broadcasteract"))
		return false;
	auto flags = obs_source_get_output_flags(s);
	if (!(flags & OBS_SOURCE_AUDIO) || flags & OBS_SOURCE_COMPOSITE)
		return false;
	bool cycle = false;
	obs_source_enum_full_tree(
	    s,
	    [](obs_source_t *, obs_source_t *child, void *p) {
		    if (!strcmp(obs_source_get_unversioned_id(child), "broadcasteract"))
			    *static_cast<bool *>(p) = true;
	    },
	    &cycle);
	return !cycle;
}
// Only levels cross the worker boundary. State names are static strings.
struct AudioReading {
	Levels levels;
	const char *state;
};
struct AudioWindow {
	struct Block {
		double sum = 0;
		uint64_t samples = 0;
		float peak = 0;
	};
	static constexpr unsigned size = 64;
	static_assert(std::atomic<unsigned>::is_always_lock_free && std::atomic<bool>::is_always_lock_free);
	Block blocks[size]{};
	std::atomic<unsigned> head{0}, tail{0};
	std::atomic<bool> overflow{false};
	size_t channels = 0;
	// OBS serializes capture callbacks for this source. Only the video thread drains them.
	static void receive(void *p, obs_source_t *, const audio_data *data, bool muted)
	{
		auto &s = *static_cast<AudioWindow *>(p);
		auto h = s.head.load(std::memory_order_relaxed);
		if (h - s.tail.load(std::memory_order_acquire) >= size) {
			s.overflow.store(true);
			return;
		}
		Block b;
		for (size_t ch = 0; ch < s.channels; ch++) {
			auto plane = reinterpret_cast<const float *>(data->data[ch]);
			if (!plane)
				continue;
			b.samples += data->frames;
			if (muted)
				continue;
			for (uint32_t i = 0; i < data->frames; i++) {
				float x = plane[i];
				if (!std::isfinite(x))
					continue;
				b.sum += double(x) * x;
				b.peak = (std::max)(b.peak, std::abs(x));
			}
		}
		s.blocks[h % size] = b;
		s.head.store(h + 1, std::memory_order_release);
	}
	AudioReading take()
	{
		auto t = tail.load(std::memory_order_relaxed), end = head.load(std::memory_order_acquire);
		Block total;
		for (; t != end; t++) {
			auto &b = blocks[t % size];
			total.sum += b.sum;
			total.samples += b.samples;
			total.peak = (std::max)(total.peak, b.peak);
		}
		tail.store(end, std::memory_order_release);
		if (overflow.exchange(false))
			return {{}, "overflow"};
		if (!total.samples)
			return {{}, "no-samples"};
		return {{float(std::sqrt(total.sum / total.samples)), total.peak, 1}, total.peak > 0 ? "signal" : "silent"};
	}
};
struct AudioInput {
	OBSWeakSource source;
	using Window = std::shared_ptr<AudioWindow>;
	Window window;
	// OBS drops capture callbacks before emitting destroy. Hold the callback data
	// until then even if the weak source expires concurrently with detach().
	Window *listener = nullptr;
	static void destroyed(void *ptr, calldata_t *) { delete static_cast<Window *>(ptr); }
	const char *disconnected = "unassigned";
	const char *last = nullptr;
	bool diagnostics = false;
	AudioReading read()
	{
		if (window) {
			auto s = OBSGetStrongRef(source);
			if (s && !obs_source_removed(s))
				return window->take();
			detach();
			disconnected = "removed";
		}
		return {{}, disconnected};
	}
	Levels take()
	{
		auto result = read();
		if (diagnostics && (!last || strcmp(last, result.state)))
			blog(LOG_INFO, "Broadcasteract audio-input=%s", result.state);
		last = result.state;
		return result.levels;
	}
	void detach()
	{
		if (!window)
			return;
		if (auto s = OBSGetStrongRef(source)) {
			obs_source_remove_audio_capture_callback(s, AudioWindow::receive, window.get());
			signal_handler_disconnect(obs_source_get_signal_handler(s), "destroy", destroyed, listener);
			delete listener;
		}
		listener = nullptr;
		source = nullptr;
		window.reset();
	}
	void attach(obs_source_t *owner, const std::string &uuid)
	{
		detach();
		char flag[2]{};
		diagnostics = GetEnvironmentVariableA("ACT_AUDIO_DIAGNOSTICS", flag, sizeof flag) == 1 && flag[0] == '1';
		last = nullptr;
		disconnected = uuid.empty() ? "unassigned" : "unavailable";
		if (uuid.empty() || !obs_get_audio())
			return;
		OBSSourceAutoRelease s = obs_get_source_by_uuid(uuid.c_str());
		if (!validAudio(owner, s))
			return;
		source = OBSGetWeakRef(s);
		window = std::make_shared<AudioWindow>();
		window->channels = audio_output_get_channels(obs_get_audio());
		listener = new Window(window);
		signal_handler_connect(obs_source_get_signal_handler(s), "destroy", destroyed, listener);
		obs_source_add_audio_capture_callback(s, AudioWindow::receive, window.get());
	}
	~AudioInput() { detach(); }
};
} // namespace act
