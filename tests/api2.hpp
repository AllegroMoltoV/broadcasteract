// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <util/platform.h>
#include <ostream>
namespace act
{
template <typename Check, typename Graphics, typename Click, typename Wait>
void testApi3(Game *game, obs_source_t *source, obs_source_t *input, const std::string &file, Check check,
	      Graphics graphics, Click click, Wait wait, std::ostream &trace)
{
	AudioWindow window;
	window.channels = 1;
	float impulse[1024]{};
	audio_data samples{};
	samples.frames = 1024;
	samples.data[0] = reinterpret_cast<uint8_t *>(impulse);
	AudioWindow::receive(&window, nullptr, &samples, false);
	auto silence = window.take().levels;
	check(silence.available && !silence.peak && !silence.rms && !window.take().levels.available, "silence and gap");
	impulse[5] = -0.5f;
	AudioWindow::receive(&window, nullptr, &samples, false);
	impulse[5] = 0;
	for (int i = 0; i < 3; i++)
		AudioWindow::receive(&window, nullptr, &samples, false);
	auto pulse = window.take().levels;
	check(pulse.peak == 0.5f && pulse.rms == 0.5f / 64, "short pulse across four blocks");
	window.channels = 2;
	float right[1024]{};
	right[10] = 1;
	samples.data[1] = reinterpret_cast<uint8_t *>(right);
	AudioWindow::receive(&window, nullptr, &samples, false);
	auto stereo = window.take().levels;
	check(stereo.peak == 1 && fabs(stereo.rms - 1 / sqrt(2048.)) < 1e-6, "stereo channel energy");
	auto one = obs_source_create("act_tone", "First signal", nullptr, nullptr);
	auto two = obs_source_create("act_tone", "Second signal", nullptr, nullptr);
	if (!one || !two) {
		check(false, "create signal");
		obs_source_release(one);
		obs_source_release(two);
		return;
	}
	auto assign = [&](obs_source_t *audio, bool video = true) {
		auto settings = obs_data_create();
		obs_data_set_string(settings, "package", file.c_str());
		obs_data_set_string(settings, "input", video ? obs_source_get_uuid(input) : "");
		obs_data_set_string(settings, "audioInput", audio ? obs_source_get_uuid(audio) : "");
		obs_source_update(source, settings);
		obs_data_release(settings);
		Sleep(300);
	};
	auto pixels = [&](bool playing) {
		graphics([&] {
			obs_enter_graphics();
			gs_texrender_t *out = nullptr;
			auto stage = gs_stagesurface_create(1280, 720, GS_RGBA);
			bool valid = false;
			if (stage && begin(out, 1280, 720)) {
				obs_source_video_render(source);
				gs_texrender_end(out);
				gs_stage_texture(stage, gs_texrender_get_texture(out));
				uint8_t *data;
				uint32_t stride;
				if (gs_stagesurface_map(stage, &data, &stride)) {
					auto alpha = [&](unsigned x, unsigned y) {
						return data[y * stride + 4 * x + 3] > 128;
					};
					valid = !alpha(300, 300) && alpha(790, 170) == playing &&
						alpha(770, 130) == playing && alpha(30, 30) == playing &&
						!alpha(810, 110);
					unsigned ink = 0;
					for (unsigned x = 740; x < 800; x++)
						for (unsigned y = 260; y < 320; y++)
							ink += alpha(x, y);
					valid &= (ink > 0) == playing;
					blog(LOG_INFO, "ACT pixels original=%d rotated=%d video=%d hud=%d text=%u",
					     alpha(300, 300), alpha(790, 170), alpha(770, 130), alpha(30, 30), ink);
					gs_stagesurface_unmap(stage);
				}
			}
			if (stage)
				gs_stagesurface_destroy(stage);
			if (out)
				gs_texrender_destroy(out);
			obs_leave_graphics();
			check(valid, playing ? "transformed output and fixed HUD" : "manual video hidden");
		});
	};
	// Compare exactly the same PCM blocks on the OBS mix with and without a listener.
	obs_set_output_source(2, one);
	obs_source_set_audio_mixers(one, 1);
	auto output = [&](const char *phase) {
		struct Event {
			uint64_t timestamp, observed;
			unsigned frames, nonzero;
			float peak;
		};
		// The nominal 0.7 s window contains about 33 mixer callbacks at 48 kHz.
		// Bound diagnostic storage only; always count every received sample.
		static constexpr unsigned capacity = 128;
		Event sent[16]{};
		struct Result {
			unsigned count = 0;
			float peak = 0;
			unsigned callbacks = 0;
			Event events[capacity]{};
		} result;
		auto read = +[](void *ptr, size_t, audio_data *d) {
			const auto now = os_gettime_ns();
			auto &r = *static_cast<Result *>(ptr);
			const auto before = r.count;
			float peak = 0;
			const auto x = reinterpret_cast<float *>(d->data[0]);
			for (unsigned i = 0; i < d->frames; i++) {
				r.count += std::abs(x[i]) > 0.0001f;
				peak = std::max(peak, std::abs(x[i]));
			}
			r.peak = std::max(r.peak, peak);
			if (r.callbacks < capacity)
				r.events[r.callbacks] = {d->timestamp, now, d->frames, r.count - before, peak};
			++r.callbacks;
		};
		obs_add_raw_audio_callback(0, nullptr, read, &result);
		float block[1024]{};
		obs_source_audio data{};
		data.samples_per_sec = 48000;
		data.frames = 1024;
		data.speakers = SPEAKERS_STEREO;
		data.format = AUDIO_FORMAT_FLOAT_PLANAR;
		data.data[0] = data.data[1] = reinterpret_cast<uint8_t *>(block);
		auto t = os_gettime_ns();
		for (int i = 0; i < 16; i++) {
			std::fill_n(block, 1024, (i >= 4 && i < 8) ? 0.25f : 0.f);
			data.timestamp = t + uint64_t(i) * 1024 * 1000000000 / 48000;
			sent[i] = {data.timestamp, os_gettime_ns(), data.frames, block[0] ? data.frames : 0u, block[0]};
			obs_source_output_audio(one, &data);
			Sleep(21);
		}
		Sleep(350);
		obs_remove_raw_audio_callback(0, read, &result);
		blog(LOG_INFO, "ACT existing mix samples=%u peak=%f", result.count, result.peak);
		auto write = [&](const char *direction, unsigned i, const Event &e) {
			trace << phase << " " << direction << " " << i << " " << e.timestamp << " " << e.observed
			      << " " << e.frames << " " << e.nonzero << " " << e.peak << "\n";
		};
		for (unsigned i = 0; i < 16; ++i)
			write("send", i, sent[i]);
		for (unsigned i = 0; i < std::min(result.callbacks, capacity); ++i)
			write("receive", i, result.events[i]);
		trace << phase << " total " << result.count << " " << result.peak << " truncated "
		      << (result.callbacks > capacity) << std::endl;
		return result;
	};
	auto baseline = output("baseline");
	auto message = [&](const char *key) {
		auto p = obs_source_properties(source);
		auto text = obs_property_description(obs_properties_get(p, "status"));
		bool found = text && strstr(text, obs_module_text(key));
		obs_properties_destroy(p);
		return found;
	};
	assign(nullptr, false);
	check(wait(4) && message("MissingBoth"), "both inputs missing");
	assign(one, false);
	check(wait(4) && message("Missing"), "only video missing");
	assign(nullptr);
	check(wait(1) && message("Ready") && message("MissingAudio"), "only audio missing");
	click("start");
	check(wait(2) && message("MissingAudio"), "play without audio assignment");
	click("stop");
	check(wait(0) && message("MissingAudio"), "stop without audio assignment");
	assign(one);
	check(wait(1) && !message("MissingAudio"), "assigned without samples");
	auto props = obs_source_properties(source);
	auto list = obs_properties_get(props, "audioInput");
	bool offered = false, cycle = false;
	if (list)
		for (size_t i = 0; i < obs_property_list_item_count(list); ++i) {
			std::string uuid = obs_property_list_item_string(list, i);
			offered |= uuid == obs_source_get_uuid(one);
			cycle |= uuid == obs_source_get_uuid(source);
		}
	obs_properties_destroy(props);
	check(offered && !cycle && !validAudio(source, source), "audio selector");
	pixels(false);
	click("start");
	check(wait(2), "combined start");
	Sleep(250);
	pixels(true);
	// No producer is active on this fixture during the boundary checks.
	auto expect = [&](const char *state, bool available, float peak) {
		auto *meter = game->meter.get();
		auto value = meter ? meter->take() : Levels{};
		check(meter && meter->last && !strcmp(meter->last, state) && value.available == uint32_t(available) &&
			      value.peak == peak && (peak ? value.rms > 0 : value.rms == 0),
		      state);
	};
	graphics([&] {
		expect("no-samples", false, 0);
		if (!game->meter || !game->meter->window)
			return;
		auto receive = [&](unsigned count, bool muted) {
			for (unsigned i = 0; i < count; ++i)
				AudioWindow::receive(game->meter->window.get(), one, &samples, muted);
		};
		receive(AudioWindow::size, false);
		expect("signal", true, 1);
		receive(AudioWindow::size + 1, false);
		expect("overflow", false, 0);
		receive(1, true);
		expect("silent", true, 0);
		right[10] = 0;
		receive(1, false);
		expect("silent", true, 0);
	});
	auto playing = output("playing");
	check(baseline.count == 4096 && baseline.peak == 0.25f && playing.count == baseline.count &&
		  playing.peak == baseline.peak,
	      "existing mix unchanged");
	obs_set_output_source(2, nullptr);
	std::atomic<bool> received = false;
	auto signal = [&](obs_source_t *s, float value, bool mute) {
		received = false;
		graphics([&] {
			game->observe = [&, value, mute] {
				if (game->overlay.count != 5)
					return;
				auto text = game->overlay.labels[4].text;
				if (!strcmp(text, mute		  ? "true,0,0"
						  : value == 0.5f ? "true,0.5,0.5"
								  : "true,0.25,0.25"))
					received = true;
			};
		});
		obs_source_set_muted(s, mute);
		obs_source_set_volume(s, 0.5f);
		float samples[1024];
		std::fill_n(samples, 1024, value);
		obs_source_audio data{};
		data.samples_per_sec = 48000;
		data.frames = 1024;
		data.speakers = SPEAKERS_STEREO;
		data.format = AUDIO_FORMAT_FLOAT_PLANAR;
		data.data[0] = data.data[1] = reinterpret_cast<uint8_t *>(samples);
		for (int j = 0; j < 10 && !received; j++) {
			data.timestamp = os_gettime_ns();
			obs_source_output_audio(s, &data);
			Sleep(22);
		}
		graphics([&] { game->observe = nullptr; });
		check(received, mute ? "muted signal" : "pre-fader signal");
	};
	auto first = os_gettime_ns();
	signal(one, 0.5f, false);
	blog(LOG_INFO, "ACT signal observed within %llu us including polling", (os_gettime_ns() - first) / 1000);
	signal(one, 0.5f, true);
	uint64_t session = 0;
	graphics([&] { session = game->session; });
	assign(two);
	signal(two, 0.25f, false);
	obs_source_release(two);
	two = nullptr;
	Sleep(240);
	graphics([&] {
		expect("removed", false, 0);
		check(game->meter && !game->meter->source && game->overlay.count == 5 &&
			  !strcmp(game->overlay.labels[4].text, "false,0,0"),
		      "audio removed");
	});
	check(!message("MissingAudio"), "removed source retains assignment");
	assign(nullptr);
	check(message("MissingAudio"), "live audio removal");
	graphics([&] { expect("unassigned", false, 0); });
	assign(one);
	check(!message("MissingAudio"), "live audio reassignment");
	graphics([&] { check(game->session == session && game->status == 2, "same game during audio changes"); });
	graphics([&] { expect("no-samples", false, 0); });
	signal(one, 0.5f, false);
	click("reload");
	Sleep(350);
	check(wait(2), "combined reload");
	graphics([&] {
		check(game->client && TerminateProcess(game->client->process.h, 7), "terminate isolated test worker");
	});
	check(wait(3), "worker exit contained");
	click("start");
	check(wait(2), "restart after worker exit");
	click("stop");
	check(wait(0), "combined stop");
	pixels(false);
	graphics([&] { check(!game->meter, "capture released"); });
	obs_source_release(one);
	obs_source_release(two);
}
} // namespace act
