// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <obs-module.h>
#include <obs.hpp>
#include <graphics/vec2.h>
#include <graphics/matrix4.h>
#include <mutex>
#include <algorithm>
#include <atomic>
#include "mask.hpp"
#include "fixed-step.hpp"
#include "client.hpp"
#include "output.hpp"
#include "addon-files.hpp"
#include "audio-input.hpp"
#include "storage.hpp"
#include "dock.hpp"
#include <filesystem>
#include <fstream>
#include <future>
#ifdef ACT_PROBE
#include "channel.hpp"
#include <functional>
#endif
namespace act {
struct Frame {
	gs_texrender_t *image = nullptr;
	gs_stagesurf_t *stage = nullptr;
	uint64_t frame = 0, run = 0;
	int64_t captured = 0, budget = 0;
	bool expired(int64_t now) const { return now - captured > budget; }
	Rect rect{};
	bool update = false;
	Mask mask{};
#ifdef ACT_TRACE
	int64_t drawn = 0, staged = 0, mapping = 0, mapped = 0, extracted = 0;
	int64_t interval = 0;
#endif
#ifdef ACT_PROBE
	int64_t ready = 0;
	double mapMs = 0;
#endif
	void clear()
	{
		if (image)
			gs_texrender_destroy(image);
		if (stage)
			gs_stagesurface_destroy(stage);
		image = nullptr;
		stage = nullptr;
		frame = 0;
	}
};

// Use the center of the selected texel. At an exact pixel boundary,
// interpolated UVs alone can round to either side on different triangles.
constexpr const char maskEffect[] = R"(
uniform float4x4 ViewProj;
uniform texture2d image;
uniform float2 pixels;
uniform float2 cells;
sampler_state pointSampler {
 Filter = Point;
 AddressU = Clamp;
 AddressV = Clamp;
};
struct Vertex {float4 pos : POSITION; float2 uv : TEXCOORD0;};
Vertex Project(Vertex v) {
 v.pos=mul(float4(v.pos.xyz,1.0),ViewProj);
 return v;
}
float4 Reduce(Vertex v) : TARGET {
 float2 cell=floor(v.uv*cells);
 float2 pixel=floor(((2.0*cell+1.0)*pixels)/(2.0*cells));
 return image.Sample(pointSampler,(pixel+0.5)/pixels);
}
technique Draw {
 pass {
  vertex_shader=Project(v);
  pixel_shader=Reduce(v);
 }
}
)";

constexpr const char spriteEffect[] = R"(
uniform float4x4 ViewProj;
uniform texture2d image;
uniform float4 region;
uniform float4 colorScale;
uniform float2 halfPixel;
uniform float grayAmount;
sampler_state spriteSampler {
 Filter = Linear;
 AddressU = Clamp;
 AddressV = Clamp;
};
struct Vertex {float4 pos : POSITION; float2 uv : TEXCOORD0;};
Vertex Project(Vertex v) {
 v.pos=mul(float4(v.pos.xyz,1.0),ViewProj);
 return v;
}
float4 Shade(Vertex v) : TARGET {
 float2 uv=region.xy+v.uv*region.zw;
 float4 c=image.Sample(spriteSampler,clamp(uv,region.xy+halfPixel,region.xy+region.zw-halfPixel));
 float y=dot(c.rgb,float3(0.299,0.587,0.114));
 c.rgb=lerp(c.rgb,float3(y,y,y),grayAmount);
 return c*colorScale;
}
technique Draw {
 pass {
  vertex_shader=Project(v);
  pixel_shader=Shade(v);
 }
}
)";

static void draw(gs_texture_t *t, Rect r, const Transform *m = nullptr, gs_effect_t *shader = nullptr,
                 const ImageStyle *style = nullptr)
{
	auto fx = style && style->w ? shader : obs_get_base_effect(OBS_EFFECT_DEFAULT);
	if (style && style->w) {
		float w = float(gs_texture_get_width(t)), h = float(gs_texture_get_height(t));
		auto &s = *style;
		vec4 rect, color;
		vec2 half;
		vec2_set(&half, .5f/w, .5f/h);
		vec4_set(&rect, s.x/w, s.y/h, s.w/w, s.h/h);
		// OBS composites premultiplied pixels, including partially transparent edges.
		float scale = s.opacity/255;
		vec4_set(&color, (s.tint>>16)*scale, ((s.tint>>8)&255)*scale, (s.tint&255)*scale, s.opacity);
		gs_effect_set_vec4(gs_effect_get_param_by_name(fx,"region"), &rect);
		gs_effect_set_vec4(gs_effect_get_param_by_name(fx,"colorScale"), &color);
		gs_effect_set_vec2(gs_effect_get_param_by_name(fx,"halfPixel"), &half);
		gs_effect_set_float(gs_effect_get_param_by_name(fx,"grayAmount"), float(s.grayscale));
	}
	gs_matrix_push();
	if (m && (m->a != 1 || m->b || m->c || m->d != 1 || m->x || m->y)) {
		matrix4 mat;
		matrix4_identity(&mat);
		mat.x.x = m->a;
		mat.x.y = m->b;
		mat.y.x = m->c;
		mat.y.y = m->d;
		mat.t.x = m->x;
		mat.t.y = m->y;
		gs_matrix_mul(&mat);
	}
	gs_matrix_translate3f(r.x, r.y, 0);
	gs_matrix_scale3f(r.w, r.h, 1);
	auto image = gs_effect_get_param_by_name(fx, "image");
	gs_effect_set_texture(image, t);

	while (gs_effect_loop(fx, "Draw"))
		gs_draw_sprite(t, 0, 1, 1);
	gs_matrix_pop();
}

static bool begin(gs_texrender_t *&target, unsigned w, unsigned h)
{
	if (!target)
		target = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
	if (!target)
		return false;
	gs_texrender_reset(target);
	if (!gs_texrender_begin(target, w, h))
		return false;
	vec4 empty{};
	gs_clear(GS_CLEAR_COLOR, &empty, 0, 0);
	gs_ortho(0, float(w), 0, float(h), -100, 100);
	return true;
}

inline bool validInput(obs_source_t *owner, obs_source_t *candidate)
{
	if (!candidate || candidate == owner || obs_source_removed(candidate) ||
	    !(obs_source_get_output_flags(candidate) & OBS_SOURCE_VIDEO))
		return false;
	struct Search {
		obs_source_t *owner;
		bool found;
	};
	Search search{owner, false};
	obs_source_enum_full_tree(
		candidate,
		[](obs_source_t *, obs_source_t *child, void *data) {
			auto &s = *static_cast<Search *>(data);
			s.found |= child == s.owner;
		},
		&search);
	return !search.found;
}
struct Game {
	Overlay overlay;
	gs_effect_t *sprite = nullptr;
	int64_t drawTime = 0;
	unsigned drawCount = 0, lagStart = 0, frameStart = 0;
	Soundboard sound;
	Storage storage;
#ifdef ACT_PROBE
	int64_t maxJs = 0, maxDraw = 0, maxPrepare = 0;
	unsigned drew = 0;
#endif
	void drawOverlay()
	{
		auto measured = sound.resources.row ? stamp() : 0;
#ifdef ACT_PROBE
		auto start = stamp();
#endif
		for (unsigned i = 0; i < overlay.count; ++i) {
			const auto &item = overlay.draws[i];
			if (item.texture)
				draw(item.texture, item.rect, &item.transform, sprite, &item.style);
			else if (manual && visible)
				draw(gs_texrender_get_texture(visible->image), item.rect, &item.transform);
		}
		if (measured) {
			drawTime += stamp() - measured;
			++drawCount;
		}
#ifdef ACT_PROBE
		maxDraw = (std::max)(maxDraw, stamp() - start);
		++drew;
#endif
	}
	obs_source_t *owner;
	OBSWeakSource input;
	std::recursive_mutex lock;

	uint64_t generation = 0, tick = 0, last = 0;
	gs_texrender_t *reduced = nullptr;
	gs_effect_t *reducer = nullptr;
	// Current capture, delayed read, worker response and last displayed frame.
	Frame frames[4];
	Frame *visible = nullptr, *pending = nullptr, *previous = nullptr;
	size_t cursor = 0;
	Frame *captureTarget()
	{
		for (size_t i = 0; i < std::size(frames); ++i) {
			auto *slot = &frames[cursor];
			cursor = (cursor + 1) % std::size(frames);
			if (slot == visible || slot == pending || slot == previous)
				continue;
#ifdef ACT_PROBE
			if (channel && channel->pending && slot->frame == channel->pending)
				continue;
#endif
			return slot;
		}
		return nullptr;
	}
	enum class Check { Pending, Received, Prepared };
	bool validResponse(Check point, int64_t now)
	{
		if (!pending || pending->frame != submitted || pending->run != session) {
			blog(LOG_WARNING, "Broadcasteract session=%llu video=identity frame=%llu slot=%llu",
			     session, submitted, pending ? pending->frame : 0ULL);
			return false;
		}
		// A submitted update may already have advanced the child. Keep its frame until commit.
		if (pending->expired(now) && !late) {
			late = true;
			const char *phase = point == Check::Pending ? "pending" : point == Check::Received ? "received" : "prepared";
			blog(LOG_DEBUG, "Broadcasteract session=%llu video=late frame=%llu phase=%s elapsed_ms=%.4f",
			     session, submitted, phase, ms(now - pending->captured));
		}
		return true;
	}
	bool late = false;
	std::atomic<unsigned> canvasW{width}, canvasH{height};
	std::unique_ptr<Client> client;
	enum class Stage { Idle, Loading, Starting, Playing, Stopping };
	Stage stage = Stage::Idle;
	std::string path, uuid, audioUuid;
	std::unique_ptr<AudioInput> meter;
	std::shared_ptr<DockPort> dock;
	void prepareControl()
	{
		if (dock)
			client->control = dock->take();
	}
	Levels measure() { return meter ? meter->take() : Levels{}; }
	using Command=DockPort::Command;
	std::atomic<Command> &command;
	std::mutex infoLock;
	std::string inputId, audioId;
	bool manual = false;
	bool unsupported = false;
	bool queuedRun = false;
	void publish(unsigned value, bool error = false)
	{
		if (value != 2)
			dock->publish({});
		{
			std::lock_guard guard(infoLock);
			if (error) {
				inputId.clear();
				audioId.clear();
			}
			unsupported = error && client && client->unsupported;
			dock->loadFailed = error;
			dock->audioUnassigned = !audioId.empty() && audioUuid.empty();
			status = value;
			sound.resources.state(value,session);
		}
		obs_source_update_properties(owner);
	}
	bool wantsRun = false;
	std::unique_ptr<obs_data_t, decltype(&obs_data_release)> queued{nullptr, obs_data_release};
	std::future<std::unique_ptr<Client>> loading;
	std::atomic<unsigned> &status;
	unsigned completed = 0;
#ifdef ACT_PROBE
	unsigned peakOps = 0, peakDraw = 0, peakSound = 0;
#endif
#ifdef ACT_TRACE
	SendTrace observation;
#endif
	uint64_t submitted = 0;
	bool stopping = false;
	static std::unique_ptr<Client> launch(std::string file, std::string bin, uint64_t gen)
	{
		try {
			auto c = std::make_unique<Client>();
			std::string bytes;
			if (!c->archives.open(std::filesystem::u8path(file),bytes)) return {};
			// The first GDI+ font lookup can stall the OBS video thread for several frames.
			static std::once_flag prepareFont;
#ifdef ACT_TRACE
			static const char *result = nullptr;
			bool ran = false;
			const auto start = stamp();
#endif
			Overlay::Preparation times;
			std::call_once(prepareFont, [&] {
#ifdef ACT_TRACE
				ran = true;
#endif
				Op label{};
				label.r.w = 24;
				strcpy_s(label.text, "0");
#ifdef ACT_TRACE
				char mode[16]{};
				if (GetEnvironmentVariableA("ACT_TRACE_FONT", mode, sizeof mode) >= sizeof mode)
					mode[0] = 0;
				if (!strcmp(mode, "score")) {
					times.trace.score = true;
					label.r.w = 46;
					strcpy_s(label.text, "000");
				}
				times.trace.pixels = label.r.w == 46 || !strcmp(mode, "pixels");
				result = Overlay::raster(label, times);
				times.trace.mark(TextTrace::Released);
#else
				Overlay::raster(label, times);
#endif
			});
#ifdef ACT_TRACE
			blog(LOG_INFO, "Broadcasteract session=%llu font=%s result=%s elapsed_ms=%.4f", gen,
			     ran ? "warmup" : "reuse", result, ms(stamp() - start));
			if (ran) {
				times.trace.report(gen, times.trace.score ? "score" : times.trace.pixels ? "pixels" : "baseline");
				TextTrace::calibrate();
			}
#endif
			auto worker = std::filesystem::u8path(bin).parent_path() / L"broadcasteract-worker.exe";
			if (!c->start(worker.wstring())) {
				blog(LOG_WARNING, "Broadcasteract session=%llu launch=%s error=0x%08lx", gen,
				     c->failureAt, c->failure);
				return {};
			}

			if (!c->submit(Action::Load, gen, 1, nullptr, {}, bytes)) {
				blog(LOG_WARNING, "Broadcasteract session=%llu load request failed", gen);
				return {};
			}
			return c;
		} catch (...) {
			blog(LOG_WARNING, "Broadcasteract session=%llu exception preparing worker", gen);
			return {};
		}
	}
#ifdef ACT_TRACE
	void logTiming()
	{
		observation.report(session);
		client->collectTiming();
		Client::Timing *rows[] = {&client->first, &client->slowCapture, &client->longest, &client->latest};
		for (auto it = std::begin(rows); it != std::end(rows); ++it) {
			auto *row = *it;
			if (!row->frame || std::any_of(std::begin(rows), it, [row](auto *r) { return r->frame == row->frame; }))
				continue;
			const auto &c = row->capture;
			if (c.start)
				blog(LOG_INFO,
				     "Broadcasteract capture session=%llu update=%llu frame=%llu captured=%lld drawn=%lld"
				     " staged=%lld next=%lld mapping=%lld mapped=%lld ready=%lld",
				     row->generation, row->update, row->frame, c.start, c.drawn, c.staged, c.next,
				     c.mapping, c.mapped, c.ready);
			blog(LOG_INFO,
			     "Broadcasteract trace session=%llu update=%llu frame=%llu hz=%lld sent=%lld received=%lld"
			     " begin=%lld end=%lld signal=%lld signalled=%lld polls=%u",
			     row->generation, row->update, row->frame, clockHz(), row->sent, row->received, row->begin,
			     row->end, row->signal, row->signalled, row->polls);
			auto check = [&](unsigned n, const Client::Timing::Check &p) {
				blog(LOG_INFO,
				     "Broadcasteract check session=%llu update=%llu frame=%llu poll=%u start=%lld finish=%lld state=%lu",
				     row->generation, row->update, row->frame, n, p.start, p.finish, p.state);
			};
			for (unsigned i = 0; i < (std::min)(row->polls, Client::Timing::capacity); ++i)
				check(i + 1, row->early[i]);
			if (row->polls > Client::Timing::capacity)
				check(row->polls, row->last);
		}
	}
#endif
	void endRun(unsigned reason)
	{
		if (drawCount) {
			blog(LOG_INFO, "Broadcasteract overlay draws=%u mean_ms=%.6f frames=%u lagged=%u",
			     drawCount, ms(drawTime)/drawCount, obs_get_total_frames()-frameStart,
			     obs_get_lagged_frames()-lagStart);
			drawTime = drawCount = 0;
		}
#ifdef ACT_TRACE
		if (client)
			logTiming();
#endif
		meter.reset();
#ifdef ACT_PROBE
		if (completed)
			blog(LOG_INFO, "Broadcasteract peaks total=%u draw=%u sound=%u", peakOps, peakDraw, peakSound);
#endif
		bool loadFailed = stage == Stage::Loading && reason == 3;
		sound.stop();
		overlay.clear();
		stage = Stage::Idle;
		publish(reason, loadFailed);
		client.reset();

		stopping = false;
		if (input && reason != 0 && reason != 1)
			detach();
		else
			release();
		blog(LOG_INFO, "Broadcasteract session status=%u updates=%u", reason, completed);
	}
	void pollRun()
	{
		if (stage == Stage::Idle)
			return;
		if (loading.valid()) {
			if (loading.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
				return;
			client = loading.get();
			if (!client) {
				endRun(3);
				return;
			}
		}
		if (!client)
			return;
#ifdef ACT_PROBE
		if (holdUntil && stage == Stage::Playing && input && client->busy() && tick - submitted < holdUntil)
			return;
#endif
		auto p = client->poll(3000);
		const auto checked = pending ? stamp() : 0;
		if (p == Poll::Failed) {
			const char *operation = stage == Stage::Loading ? "load" : stage == Stage::Starting ? "start" :
						stage == Stage::Stopping ? "stop" : "update";
			blog(LOG_WARNING, "Broadcasteract session=%llu operation=%s failed=%s detail=%s%s",
			     session, operation, client->failureReason, client->detail, client->evalSuffix().c_str());
			if (client->result.failure == Failure::Png) {
				const auto &error = client->result.imageError;
				blog(LOG_WARNING, "Broadcasteract session=%llu wic=%s hr=0x%08x", session, error.name(),
				     unsigned(error.hr));
			}
			endRun(3);
			return;
		}
		if (p == Poll::Pending) {
			if (stage == Stage::Playing && input && !stopping && !validResponse(Check::Pending, checked))
				endRun(3);
			return;
		}
		if (stage == Stage::Stopping) {
			endRun(0);
			return;
		}
		if (stage == Stage::Loading) {
			auto &r = client->result;
			if (wantsRun && r.gameId[0]) {
				auto folder = obs_module_config_path("saves");
				bool ready = storage.begin(session, folder, path, r.gameId,
							   client->initial, client->saveState);
				bfree(folder);
				if (!ready)
					return;
			}
			if (r.skippedAddons || client->archives.overflow) {
				std::string warning=client->archives.overflow?obs_module_text("AddonLimit"):"";
				const char *messages[]={"","AddonInvalid","AddonTarget","AddonVersion","AddonDuplicate","AddonLimit","AddonChanged"};
				for(unsigned i=1;i<=maxAddons;i++) {
					auto issue=unsigned(r.issues[i]);
					if(!issue || issue>=std::size(messages)) continue;
					warning+="\n"+client->archives.filename(i)+"  "+obs_module_text(messages[issue]);
				}
				dock->warn(warning);
			}
			if (r.skippedAddons)
				blog(LOG_WARNING, "Broadcasteract ignored addon files=%u; check format, IDs and resource limits", r.skippedAddons);
			{
				std::lock_guard guard(infoLock);
				inputId = r.id;
				audioId = r.audioId;
				manual = r.manual != 0;
			}
			canvasW = r.w;
			canvasH = r.h;
			if (r.id[0] && !input && !attach(uuid)) {
				endRun(4);
				return;
			}
			if (!r.id[0] && input)
				detach();
			if (!wantsRun) {
				endRun(1);
				return;
			}
			if (r.audioId[0]) {
				meter = std::make_unique<AudioInput>();
				meter->attach(owner, audioUuid);
			}
			if (!client->submit(Action::Run, session, 2)) {
				blog(LOG_WARNING, "Broadcasteract session=%llu send-run=%s", session, client->failureReason);
				endRun(3);
				return;
			}
			stage = Stage::Starting;
			return;
		}
		if (stage == Stage::Starting) {
			stage = Stage::Playing;
			if (sound.resources.row) {
				frameStart = obs_get_total_frames();
				lagStart = obs_get_lagged_frames();
			}
			publish(2);
			blog(LOG_INFO, "Broadcasteract running %ux%u input=%d", canvasW.load(), canvasH.load(),
			     int(input != nullptr));
		} else if (p == Poll::Applied && !stopping) {
			if (input && !validResponse(Check::Received, checked)) {
				endRun(3);
				return;
			}
			if(!completed || client->result.mediaChanged)
				blog(LOG_INFO,"Broadcasteract media frame=%u read=%llu decoded=%u bytes=%u catalog=%u",completed,
				     client->archives.bytes.load(),client->result.decoded,client->bank->used,client->result.catalogBytes);
			auto &batch = client->result.batch;
#ifdef ACT_PROBE
			unsigned sounds = 0;
			for (unsigned i = 0; i < batch.count; ++i)
				sounds += batch.ops[i].kind == Kind::Sound;
			peakOps = (std::max)(peakOps, batch.commands());
			peakDraw = (std::max)(peakDraw, batch.count - sounds);
			peakSound = (std::max)(peakSound, sounds);
#endif
			Overlay::Preparation times;
#ifdef ACT_TRACE
			const auto start = pending ? checked : stamp();
#endif
			obs_enter_graphics();
#ifdef ACT_PROBE
			const auto entered = stamp();
			maxJs = (std::max)(maxJs, client->result.jsTicks);
#endif
			if(client->result.mediaChanged) overlay.clear();
			bool ok = true;
			for (unsigned i=0; !sprite && i<batch.count; ++i) {
				if (!batch.ops[i].style.w) continue;
				sprite = gs_effect_create(spriteEffect, "broadcasteract-sprite.effect", nullptr);
				ok = sprite != nullptr;
				break;
			}
			ok = ok && overlay.prepare(batch, *client->bank, times);
#ifdef ACT_PROBE
			const auto prepared = stamp();
#endif
			obs_leave_graphics();
			const auto finished = stamp();
			auto now = finished;
#ifdef ACT_PROBE
			maxPrepare = (std::max)(maxPrepare, prepared - entered);
			if (input && commitClock)
				now = commitClock(*pending);
#endif
			const bool valid = !input || validResponse(Check::Prepared, now);
#ifdef ACT_TRACE
			observation.hits += times.hits;
			observation.generated += times.textCount;
			if ((!completed || !valid || !ok) && times.textCount == 1)
				times.trace.report(session, "game");
			if (!completed || !ok || !valid) {
				blog(ok && valid ? LOG_INFO : LOG_WARNING,
				     "Broadcasteract session=%llu prepare_update=%u total_ms=%.4f enter_ms=%.4f"
				     " images=%u image_ms=%.4f labels=%u text_ms=%.4f upload_ms=%.4f other_ms=%.4f leave_ms=%.4f",
				     session, completed + 1, ms(finished - start), ms(entered - start), times.imageCount,
				     ms(times.images), times.textCount, ms(times.text - times.upload), ms(times.upload),
				     ms(prepared - entered - times.images - times.text), ms(finished - prepared));
			}
#endif
			if (!valid) {
				endRun(3);
				return;
			}
			if (!ok || !sound.play(batch, *client->bank)) {
				blog(LOG_WARNING, "Broadcasteract session=%llu output=%s frame=%llu", session,
				     ok ? "audio" : "overlay", submitted);
				endRun(3);
				return;
			}
			const auto &panel = client->result.panel;
			dock->publish(panel);
			if (client->saveState != SaveState::Disabled)
				client->saveState = storage.commit(session, client->result.save);
			visible = pending;
			pending = nullptr;
			++completed;
			sound.resources.frame(*client->bank,batch,completed);
#ifdef ACT_TRACE
			if (visible)
				observation.commit(finished - visible->captured);
#endif
#ifdef ACT_PROBE
			if (observe)
				observe();
#endif
		}
		if (stopping || client->result.ended) {
			visible = nullptr;
			if (!client->submit(Action::Stop, session, tick + 4)) {
				endRun(3);
				return;
			}
			stage = Stage::Stopping;
			return;
		}
		if (!input && obs_source_showing(owner)) {
			if (!video.fps_num && !obs_get_video_info(&video))
				return;
			if (cadence.due(obs_get_video_frame_time(), video.fps_num, video.fps_den)) {
				static const Mask empty{};
				prepareControl();
				if (!client->submit(Action::Update, session, tick + 3, &empty, {}, {}, measure()))
					endRun(3);
			}
		}
	}
	uint64_t session = 0;
	FixedStep cadence{};
	obs_video_info video{};
#ifdef ACT_PROBE
	Channel *channel = nullptr;
	std::function<void()> observe;
	std::function<int64_t(const Frame &)> commitClock;
	unsigned holdUntil = 0, delayMs = 0, delayAt = 1, delayCount = 1;
	unsigned captures = 0, repeats = 0, invalid = 0;
	void (*present)(const Frame &, double, double) = nullptr;
#endif
	explicit Game(obs_source_t *s) : sound(s?obs_source_get_uuid(s):nullptr), owner(s), dock(connectDock(s?obs_source_get_uuid(s):nullptr)),
		command(dock->command),status(dock->status) {}
	bool request(const char *name)
	{
		if(!name || !owner || obs_source_removed(owner)) return false;
		if(!strcmp(name,"stop")) return dock->request(Command::Stop);
		if(!strcmp(name,"reload")) return dock->request(Command::Reload);
		return !strcmp(name,"start") && obs_source_showing(owner) && dock->request(Command::Start);
	}
	void reset()
	{
		++generation;
		cadence = {};
		video = {};
		visible = pending = previous = nullptr;
		for (auto &f : frames)
			f.frame = 0;
	}
	void release()
	{
		reset();
		obs_enter_graphics();
		for (auto &f : frames)
			f.clear();
		if (reduced)
			gs_texrender_destroy(reduced);

		reduced = nullptr;
		obs_leave_graphics();
	}
	bool lost() const
	{
		if (!input)
			return false;
		auto source = OBSGetStrongRef(input);
		return !source || obs_source_removed(source);
	}
	bool attach(const std::string &id)
	{
		std::lock_guard guard(lock);
		OBSSourceAutoRelease s = id.empty() ? nullptr : obs_get_source_by_uuid(id.c_str());
		if (!validInput(owner, s) || !obs_source_add_active_child(owner, s))
			return false;
		input = OBSGetWeakRef(s);
		reset();
		return true;
	}
	void detach()
	{
		std::lock_guard guard(lock);
		if (!input)
			return;
		auto old = OBSGetStrongRef(input);
		input = nullptr;
		if (old)
			obs_source_remove_active_child(owner, old);
		release();
	}
	~Game()
	{
		detach();
		if (reducer || sprite) {
			obs_enter_graphics();
			if (reducer) gs_effect_destroy(reducer);
			if (sprite) gs_effect_destroy(sprite);
			obs_leave_graphics();
		}
	}
	void assign(obs_data_t *settings, bool run = false)
	{
		std::lock_guard guard(lock);
		auto file = std::string(obs_data_get_string(settings, "package"));
#ifdef ACT_PROBE
		if (file.empty() && path.empty())
			run = obs_data_get_bool(settings, "running");
#endif
		auto selected = std::string(obs_data_get_string(settings, "input"));
		auto soundId = std::string(obs_data_get_string(settings, "audioInput"));
		if (!file.empty() || !path.empty()) {
			// Changing only the audio selection must not cancel a pending start.
			if (!run && !queued && file == path && selected == uuid && soundId != audioUuid &&
			    (stage == Stage::Loading || stage == Stage::Starting)) {
				audioUuid = soundId;
				if (meter)
					meter->attach(owner, audioUuid);
				return;
			}
			if (loading.valid() && loading.wait_for(std::chrono::seconds(0)) != std::future_status::ready) {
				queuedRun = run;
				queued.reset(obs_data_create());
				obs_data_apply(queued.get(), settings);
				status = 5;
				sound.resources.state(5,session);
				return;
			}
			queued.reset();
			if (!run && stage == Stage::Playing && file == path && selected == uuid) {
				if (meter && soundId != audioUuid) {
					audioUuid = soundId;
					meter->attach(owner, audioUuid);
					if (dock->audioUnassigned.exchange(audioUuid.empty()) != audioUuid.empty())
						obs_source_update_properties(owner);
					return;
				}
				stopping = true;
				return;
			}
			meter.reset();
			audioUuid = soundId;
			sound.stop();
			overlay.clear();
			client.reset();
			stage = Stage::Idle;
			stopping = false;
			if (input && (file != path || selected != uuid || lost()))
				detach();
			else
				reset();
			if (file != path) {
				std::lock_guard guard(infoLock);
				{
					inputId.clear();
					audioId.clear();
				}
			}
			path = file;
			uuid = selected;
			wantsRun = run;
			completed = 0;
#ifdef ACT_PROBE
			peakOps = peakDraw = peakSound = 0;
#endif
#ifdef ACT_TRACE
			observation = {};
#endif
			if (path.empty()) {
				publish(6);
				return;
			}
			++session;
			// Saved settings and hotkeys bypass the file picker.
			const auto dot = path.find_last_of('.');
			if (dot == std::string::npos || _stricmp(path.c_str() + dot, ".bactgame") != 0) {
				publish(7);
				return;
			}
			stage = Stage::Loading;
			dock->warn({});
			publish(5);
			loading = std::async(std::launch::async, launch, path,
					     std::string(obs_get_module_binary_path(obs_current_module())), session);
		} else {
			detach();
#ifndef ACT_PROBE
			return;
#endif
		}
#ifdef ACT_PROBE
		if (run && path.empty())
			attach(selected);
#endif
	}
	void step()
	{
		++tick;
		dock->savingFailed=storage.failed();
		auto cmd = command.exchange(Command::None);
		if (cmd != Command::None) {
			if (cmd == Command::Stop) {
				dock->publish({});
				sound.stop();
				queuedRun = false;
				wantsRun = false;
				if (stage == Stage::Playing || stage == Stage::Starting)
					stopping = true;
			} else if (cmd == Command::Reload || (stage != Stage::Playing && stage != Stage::Starting)) {
				auto s = obs_source_get_settings(owner);
				if (cmd==Command::Start && !obs_source_showing(owner)) { obs_data_release(s); return; }
				if (*obs_data_get_string(s, "package"))
					assign(s, cmd == Command::Start || stage == Stage::Playing ||
							  stage == Stage::Starting);
				else
					publish(6);
				obs_data_release(s);
			}
		}
		if (queued && loading.valid() &&
		    loading.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
			loading.get();
			auto next = std::move(queued);
			assign(next.get(), queuedRun);
		}
		if (stage != Stage::Idle) {
			if (lost()) {
				endRun(4);
				return;
			}
			if (stage == Stage::Playing && !obs_source_showing(owner) && !stopping) {
				endRun(0);
				return;
			}
			pollRun();
		}
#ifdef ACT_PROBE
		if (channel && channel->halted && input) {
			std::lock_guard guard(lock);
			detach();
		}
#endif
		if (lost()) {
			detach();
			if (!path.empty())
				publish(4);
		}
		if (input && !obs_source_showing(owner) && reduced)
			release();
	}
	bool capture(Frame &f, unsigned w, unsigned h, obs_source_t *source)
	{
		f.frame = 0;
		const bool configured = obs_get_video_info(&video) && video.fps_num && video.fps_den;
		f.run = session;
		f.budget = configured ? FixedStep::videoBudget(clockHz(), video.fps_num, video.fps_den) : 0;
#ifdef ACT_TRACE
		f.interval = f.budget ? clockHz() * video.fps_den / video.fps_num : 0;
#endif
		f.update = configured && cadence.due(obs_get_video_frame_time(), video.fps_num, video.fps_den);
#ifdef ACT_PROBE
		if (channel && !channel->probe)
			f.update = true;
#endif
		if (!f.stage)
			f.stage = gs_stagesurface_create(cols, rows, GS_RGBA);
		if (!f.stage || !begin(f.image, w, h))
			return false;
		f.captured = stamp();
#ifdef ACT_PROBE
		++captures;
#endif
		obs_source_video_render(source);
#ifdef ACT_TRACE
		f.drawn = stamp();
#endif
#ifdef ACT_PROBE
		if (channel) {
			channel->capture(generation, tick, f.captured);
			if (!f.update)
				if (auto r = channel->find(tick))
					r->end = "intermediate";
		}
#endif
		gs_texrender_end(f.image);
		if (!reducer)
			reducer = gs_effect_create(maskEffect, "broadcasteract-mask.effect", nullptr);
		if (!reducer || !begin(reduced, cols, rows))
			return false;
		gs_blend_state_push();
		gs_blend_function(GS_BLEND_ONE, GS_BLEND_ZERO);
		vec2 size, grid;
		vec2_set(&size, float(w), float(h));
		vec2_set(&grid, float(cols), float(rows));
		gs_effect_set_vec2(gs_effect_get_param_by_name(reducer, "pixels"), &size);
		gs_effect_set_vec2(gs_effect_get_param_by_name(reducer, "cells"), &grid);
		auto texture = gs_texrender_get_texture(f.image);
		gs_effect_set_texture(gs_effect_get_param_by_name(reducer, "image"), texture);
		while (gs_effect_loop(reducer, "Draw"))
			gs_draw_sprite(texture, 0, cols, rows);
		gs_blend_state_pop();
		gs_texrender_end(reduced);
		gs_stage_texture(f.stage, gs_texrender_get_texture(reduced));
#ifdef ACT_TRACE
		f.staged = stamp();
#endif
		f.rect = Rect::fit(w, h, canvasW.load(), canvasH.load());
		f.frame = tick;
		return true;
	}
	bool read(Frame &f)
	{
		uint8_t *p = nullptr;
		uint32_t stride = 0;
#ifdef ACT_PROBE
		auto start = stamp();
#endif
#ifdef ACT_TRACE
		f.mapping = stamp();
#endif
		if (!gs_stagesurface_map(f.stage, &p, &stride))
			return false;
#ifdef ACT_TRACE
		f.mapped = stamp();
#endif
#ifdef ACT_PROBE
		f.mapMs = ms(stamp() - start);
#endif
		extractAlpha(f.mask, p, stride);
		gs_stagesurface_unmap(f.stage);
#ifdef ACT_TRACE
		f.extracted = stamp();
#endif
#ifdef ACT_PROBE
		f.ready = stamp();
#endif
		return true;
	}
	void render()
	{
		bool preview = !path.empty() && (stage != Stage::Playing || stopping);
#ifdef ACT_PROBE
		if (channel && channel->halted)
			return;
#endif
		if (!preview && !input && stage == Stage::Playing && obs_source_showing(owner)) {
			drawOverlay();
			return;
		}
		if (!input)
			return;
		auto source = OBSGetStrongRef(input);
		if (!source || obs_source_removed(source) || !obs_source_showing(owner))
			return;
		auto w = obs_source_get_width(source), h = obs_source_get_height(source);
		if (preview) {
			if (manual || stage == Stage::Loading)
				return;
			if (w && h) {
				auto r = Rect::fit(w, h, canvasW.load(), canvasH.load());
				gs_matrix_push();
				gs_matrix_translate3f(r.x, r.y, 0);
				gs_matrix_scale3f(r.w / w, r.h / h, 1);
				obs_source_video_render(source);
				gs_matrix_pop();
			}
			return;
		}
		if (!w || !h) {
			if (client) {
				endRun(4);
				return;
			}
			reset();
			return;
		}
		if (last != tick) {
			last = tick;
			auto *current = captureTarget();
			if (!current) {
				blog(LOG_WARNING, "Broadcasteract session=%llu no free video slot", session);
			} else if (!capture(*current, w, h, source)) {
				if (client) {
					blog(LOG_WARNING, "Broadcasteract session=%llu capture failed frame=%llu", session, tick);
					endRun(3);
					return;
				}
				reset();
				return;
			}
			auto *candidate = previous;
			previous = current;
#ifdef ACT_PROBE
			if (channel) {
				Packet reply{};
				if (channel->read(reply, tick) && reply.replyGeneration == generation) {
					auto *match = std::find_if(std::begin(frames), std::end(frames),
								   [&](const Frame &f) { return f.frame == reply.replyFrame; });
					if (channel->appliedRun != generation) {
						channel->appliedRun = generation;
						channel->applied = 0;
					}
					auto trace = channel->find(reply.replyFrame);
					if (match == std::end(frames) || channel->expired(tick, reply.replyFrame)) {
						if (trace)
							trace->end = "expired";
						channel->halted = true;
					} else if (reply.counter == channel->applied + 1 &&
						   (channel->probe ? reply.value == match->rect.at(match->mask, 258, 270)
								   : match->mask == reply.result)) {
						++channel->applied;
						if (trace) {
							trace->end = "shown";
							trace->shown = stamp();
						}
						visible = match;
						if (present)
							present(*match, ms(reply.finished - channel->sent),
								ms(stamp() - channel->sent));
					} else {
						if (trace)
							trace->end = "invalid";
						++invalid;
						channel->halted = true;
					}
				}
			}
			if (channel && channel->halted) {
				visible = nullptr;
				return;
			}
#endif
			if (current && current->budget && candidate && candidate->frame == tick - 1 && candidate->update &&
			    (!client || (!client->busy() && !candidate->expired(stamp()))) && read(*candidate)) {
				auto &prev = *candidate;
				if (client) {
					const auto beforeSend = stamp();
					if (!prev.expired(beforeSend)) {
						submitted = prev.frame;
#ifdef ACT_PROBE
						const auto index = completed + 1;
						client->delayMs = index >= delayAt && index - delayAt < delayCount ? delayMs : 0;
#endif
						prepareControl();
						if (!client->submit(Action::Update, session, submitted, &prev.mask,
								    prev.rect, {}, measure())) {
							blog(LOG_WARNING, "Broadcasteract session=%llu send-update failed frame=%llu",
							     session, submitted);
							endRun(3);
							return;
						}
#ifdef ACT_TRACE
						observation.observe(beforeSend - prev.captured, client->sentAt() - prev.captured,
								    prev.budget, prev.interval);
						client->current.capture = {prev.captured, prev.drawn, prev.staged, current->captured,
									   prev.mapping, prev.mapped, prev.extracted};
#endif
						pending = &prev;
						late = false;
					}
				}
#ifdef ACT_PROBE
				else if (channel) {
					if (auto row = channel->find(prev.frame)) {
						row->ready = prev.ready;
						row->map = prev.mapMs;
					}
					if (!channel->send(generation, prev.frame, prev.mask) &&
					    channel->pending == prev.frame)
						channel->fail("send", tick);
				} else {
					visible = &prev;
					if (present)
						present(prev, 0, 0);
				}
#else
				else
					visible = &prev;
#endif
			}
		}
#ifdef ACT_PROBE
		else
			++repeats;
		if (channel && visible)
			if (auto row = channel->find(tick))
				row->displayed = visible->frame;
#endif
		if (!manual && !visible && !path.empty() && last == tick && !obs_source_removed(source)) {
			if (previous && previous->frame == tick && previous->image)
				draw(gs_texrender_get_texture(previous->image), previous->rect);
		}
		if (!manual && visible && !obs_source_removed(source))
			draw(gs_texrender_get_texture(visible->image), visible->rect);
		if (visible && !obs_source_removed(source))
			drawOverlay();
	}
};
} // namespace act
