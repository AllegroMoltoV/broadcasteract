// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "session.hpp"
#include "music.hpp"
#include "process.hpp"
#include "resources.hpp"
#ifdef ACT_TRACE
#include "update-trace.hpp"
#endif
#include <obs-module.h>
#include <util/platform.h>
#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <atomic>
#include <memory>
namespace act {
// Only the video thread publishes a slot. The mixer owns the contents until it releases the slot.
struct Soundboard {
	Resources resources;
	explicit Soundboard(const char *uuid=nullptr) : resources(uuid) {}
	struct Voice {
		std::atomic<uint64_t> ticket{0};
		// Only the producer reads the ID. A request can arrive while the mixer owns the ticket.
		uint64_t playback = 0;
		static_assert(std::atomic<Fade>::is_always_lock_free);
		std::atomic<Fade> pending{Fade{-1,0}};
		Ramp gain;
		bool loop, stopping;
		uint64_t epoch, position;
		unsigned rate, channels, frames;
		std::unique_ptr<int16_t[]> samples;
	};
	Voice voices[maxVoices];
	Player player;
	// Session gains survive song switches. OBS source gains live separately on the dock port.
	std::atomic<float> gameSe{1};
	std::atomic<uint64_t> epoch{1}, published{0};
	uint64_t nextTime = 0, mixEpoch = 0;
	static constexpr uint64_t mixing = UINT64_MAX;
	void stop()
	{
		epoch.fetch_add(1);
		gameSe = 1.f;
		std::lock_guard<std::mutex> guard(player.lock);
		player.gameGain = 1.f;
		player.reset();
		for (auto &v : voices) {
			auto id = v.ticket.load();
			if (id && id != mixing)
				v.ticket.compare_exchange_strong(id, 0);
		}
	}
	bool play(const Batch &batch, const LocalBank &bank)
	{
		if (!player.apply(batch.music,bank,batch.bgm)) return false;
		if (batch.se.commands) gameSe = batch.se.value;
		unsigned available = 0, requested = 0;
		for (unsigned i = 0; i < batch.count; ++i)
			requested += batch.ops[i].kind == Kind::Sound;
		auto send = [&](Voice &v) {
			if (!v.playback) return;
			for (unsigned j=batch.fadeCount; j>0; --j) {
				auto &request = batch.fades[j-1];
				if (request.id != v.playback) continue;
				v.pending.store(request.fade);
				break;
			}
		};
		if (batch.fadeCount)
			for (auto &v : voices) send(v);
		if (!requested) return true;
		Voice *slots[maxVoices];
		for (auto &v : voices) {
			if (v.ticket.load())
				continue;
			slots[available++] = &v;
			if (available == requested)
				break;
		}
		if (requested > available)
			return false;
		for (unsigned i = 0; i < requested; ++i) {
			auto &samples = slots[i]->samples;
			if (!samples)
				samples.reset(new (std::nothrow) int16_t[pcmCapacity / sizeof(int16_t)]);
			if (!samples)
				return false;
		}
		unsigned index = 0;
		auto last = published.load();
		auto current = epoch.load();
		for (unsigned i = 0; i < batch.count; ++i) {
			auto &o = batch.ops[i];
			if (o.kind != Kind::Sound)
				continue;
			auto v = slots[index++];
			auto a = bank.items[o.id];
			memcpy(v->samples.get(), bank.data.get() + a.offset, a.size);
			v->rate = a.w;
			v->channels = a.h;
			v->frames = a.size / (2 * a.h);
			v->epoch = current;
			v->position = 0;
			v->playback = o.playback.id;
			v->loop = o.playback.loop != 0;
			v->stopping = false;
			v->gain.set({v->playback ? o.playback.volume : 1.f,0});
			v->pending.store({-1,0});
			send(*v);
			v->ticket.store(++last);
		}
		published.store(last);
		return true;
	}
	bool mix(uint64_t *ts, audio_output_data *out, size_t channels, size_t rate,
	         float dockBgm=1, float dockSe=1)
	{
		auto generation=resources.running.load();
		auto last = published.load(), current = epoch.load();
		const float se = gameSe.load() * dockSe;
		if (current != mixEpoch) {
			nextTime = 0;
			mixEpoch = current;
		}
		float stereo[2][AUDIO_OUTPUT_FRAMES]{};
		bool any = false;
		unsigned effects = 0;
		for (auto &v : voices) {
			auto id = v.ticket.load();
			if (!id)
				continue;
			if (id > last || !v.ticket.compare_exchange_strong(id, mixing))
				continue;
			if (v.epoch != current) {
				v.ticket.store(0);
				continue;
			}
			++effects;
			auto request = v.pending.exchange({-1,0});
			if (request.target >= 0) {
				v.gain.set(request);
				v.stopping = request.target == 0;
			}
			const uint64_t end = uint64_t(v.frames)*rate;
			for (unsigned j = 0; j < AUDIO_OUTPUT_FRAMES; ++j) {
				if (v.stopping && !v.gain.duration) break;
				if (v.position >= end) {
					if (!v.loop) break;
					v.position %= end;
				}
				auto frame = v.position / rate;
				auto ptr = v.samples.get() + frame * v.channels;
				stereo[0][j] += ptr[0] / 32768.f * v.gain.value * se;
				stereo[1][j] += ptr[v.channels - 1] / 32768.f * v.gain.value * se;
				v.gain.step(1.0/rate);
				v.position += v.rate;
				any = true;
			}
			bool finished = (!v.loop && v.position >= end) || (v.stopping && !v.gain.duration);
			v.ticket.store(finished ? 0 : id);
			// A stop concurrent with mixing may have skipped this owned slot.
			if (current != epoch.load())
				v.ticket.compare_exchange_strong(id, 0);
		}
		unsigned high=0;
		any |= player.mix(stereo[0],stereo[1],AUDIO_OUTPUT_FRAMES,unsigned(rate),effects,generation?&high:nullptr,dockBgm);
		if(generation) resources.audio(generation,effects,high);
		if (!any || current != epoch.load()) {
			nextTime = 0;
			return false;
		}
		*ts = nextTime ? nextTime : os_gettime_ns();
		nextTime = *ts + 1000000000ull * AUDIO_OUTPUT_FRAMES / rate;
		{
			for (size_t c = 0; c < channels; ++c) {
				auto dst = out->data[c];
				if (channels == 1)
					for (unsigned j = 0; j < AUDIO_OUTPUT_FRAMES; ++j)
						dst[j] = (stereo[0][j] + stereo[1][j]) * .5f;
				else if (c < 2)
					memcpy(dst, stereo[c], sizeof stereo[c]);
				else
					memset(dst, 0, sizeof stereo[0]);
			}
		}
		return true;
	}
};
struct Overlay {
	ULONG_PTR token = 0;
	Overlay()
	{
		Gdiplus::GdiplusStartupInput config;
		Gdiplus::GdiplusStartup(&token, &config, nullptr);
	}
	struct Label {
		gs_texture_t *texture = nullptr;
		char text[128]{};
		float size = 0;
	};
	Label labels[maxOps];
	gs_texture_t *images[maxAssets]{};
	// Textures belong to images/labels. A null texture selects the live video frame.
	struct Draw {
		Transform transform;
		Rect rect;
		gs_texture_t *texture;
		ImageStyle style;
	};
	Draw draws[maxOps]{};
	unsigned count = 0;
	void clear()
	{
		obs_enter_graphics();
		for (auto &l : labels) {
			if (l.texture)
				gs_texture_destroy(l.texture);
			l = {};
		}
		for (auto &t : images) {
			if (t)
				gs_texture_destroy(t);
			t = nullptr;
		}
		obs_leave_graphics();
		count = 0;
	}
	~Overlay()
	{
		clear();
		if (token)
			Gdiplus::GdiplusShutdown(token);
	}
	struct Preparation {
#ifdef ACT_TRACE
		TextTrace trace;
		unsigned hits = 0;
		int64_t images = 0, text = 0, upload = 0;
		unsigned imageCount = 0, textCount = 0;
#endif
	};
	// Without a destination, warm the font on the loader thread without touching graphics resources.
	static const char *raster(const Op &o, [[maybe_unused]] Preparation &times, Label *destination = nullptr)
	{
		using namespace Gdiplus;
#ifdef ACT_TRACE
		times.trace.mark(TextTrace::Start);
#endif
		wchar_t str[128];
		if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, o.text, -1, str, 128))
			return "utf8";
		Font font(L"Segoe UI", o.r.w, FontStyleBold, UnitPixel);
		Bitmap scratch(1, 1);
		Graphics measure(&scratch);
		RectF bounds;
		if (measure.MeasureString(str, -1, &font, PointF(0, 0), &bounds) != Ok)
			return "measure";
		int w = int(ceil(bounds.Width)) + 2, h = int(ceil(bounds.Height)) + 2;
		if (w < 1 || h < 1 || w > 8192 || h > 2048 || w * h > 1024 * 1024)
			return "bounds";
#ifdef ACT_TRACE
		times.trace.mark(TextTrace::Measured);
#endif
		Bitmap canvas(w, h, PixelFormat32bppPARGB);
		{
			Graphics g(&canvas);
			g.Clear(Color(0, 0, 0, 0));
			g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
			SolidBrush white(Color(255, 255, 255, 255));
			if (g.DrawString(str, -1, &font, PointF(0, 0), &white) != Ok)
				return "draw";
		}
#ifdef ACT_TRACE
		times.trace.mark(TextTrace::Drawn);
		if (!destination && !times.trace.pixels)
#else
		if (!destination)
#endif
			return "ok";
		BitmapData d{};
		Gdiplus::Rect r(0, 0, w, h);
		if (canvas.LockBits(&r, ImageLockModeRead, PixelFormat32bppPARGB, &d) != Ok)
			return "pixels";
#ifdef ACT_TRACE
		times.trace.mark(TextTrace::Locked);
		if (!destination) {
			auto status = canvas.UnlockBits(&d);
			times.trace.mark(TextTrace::Unlocked);
			return status == Ok ? "ok" : "unlock";
		}
#endif
		auto ptr = static_cast<const uint8_t *>(d.Scan0);
		if (d.Stride == 4 * w) {
#ifdef ACT_TRACE
			const auto start = stamp();
#endif
			destination->texture = gs_texture_create(w, h, GS_BGRA, 1, &ptr, 0);
#ifdef ACT_TRACE
			times.upload += stamp() - start;
#endif
		}
#ifdef ACT_TRACE
		times.trace.mark(TextTrace::Uploaded);
#endif
		canvas.UnlockBits(&d);
#ifdef ACT_TRACE
		times.trace.mark(TextTrace::Unlocked);
#endif
		return destination->texture ? "ok" : "upload";
	}
	bool prepare(const Batch &next, const LocalBank &b, Preparation &times)
	{
		count = 0;
		for (unsigned i = 0; i < next.count; ++i) {
			const auto &o = next.ops[i];
			if (o.kind == Kind::Sound || (o.kind == Kind::Text && !o.text[0]))
				continue;
			auto rect = o.r;
			gs_texture_t *texture = nullptr;
			if (o.kind == Kind::Image) {
				auto &image = images[o.id];
				if (!image) {
					auto a = b.items[o.id];
					const uint8_t *ptr = b.data.get() + a.offset;
#ifdef ACT_TRACE
					const auto start = stamp();
#endif
					image = gs_texture_create(a.w, a.h, GS_BGRA, 1, &ptr, 0);
#ifdef ACT_TRACE
					times.images += stamp() - start;
					++times.imageCount;
#endif
					if (!image)
						return false;
				}
				texture = image;
			} else if (o.kind == Kind::Text) {
				auto &l = labels[i];
				if (l.size != o.r.w || strcmp(l.text, o.text)) {
					if (l.texture)
						gs_texture_destroy(l.texture);
					l.texture = nullptr;
#ifdef ACT_TRACE
					const auto start = stamp();
#endif
					if (token)
						raster(o, times, &l);
#ifdef ACT_TRACE
					times.trace.mark(TextTrace::Released);
					times.text += stamp() - start;
					++times.textCount;
#endif
					if (!l.texture)
						return false;
					l.size = o.r.w;
					memcpy(l.text, o.text, sizeof o.text);
				}
#ifdef ACT_TRACE
				else
					++times.hits;
#endif
				texture = l.texture;
				rect.w = float(gs_texture_get_width(texture));
				rect.h = float(gs_texture_get_height(texture));
			}
			draws[count++] = {o.transform, rect, texture, o.style};
		}
		return true;
	}
};
} // namespace act
