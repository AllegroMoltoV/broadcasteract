// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <obs-module.h>
#include <obs.hpp>
#include <graphics/vec2.h>
#include <graphics/matrix4.h>
#include <mutex>
#include <atomic>
#include "mask.hpp"
#include "fixed-step.hpp"
#include "client.hpp"
#include "output.hpp"
#include "audio-input.hpp"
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
	uint64_t frame = 0;
	Rect rect{};
	bool update = false;
	Mask mask{};
#ifdef ACT_PROBE
	int64_t captured = 0, ready = 0;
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

static void draw(gs_texture_t *t, Rect r, const Transform *m = nullptr)
{
	auto fx = obs_get_base_effect(OBS_EFFECT_DEFAULT);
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
#ifdef ACT_PROBE
	struct TickMark {
		uint64_t tick, generation, input, slot, submit, applied;
		int64_t start, capture, captured, read, ready, sent, check, checked, shot;
		int status;
	};
	struct Timeline {
		TickMark ticks[512]{};
		WorkerMark worker[160]{};
	};
	std::unique_ptr<Timeline> timeline;
	TickMark *row() { return timeline ? &timeline->ticks[tick % 512] : nullptr; }
#endif
	Overlay overlay;
	Soundboard sound;
#ifdef ACT_PROBE
	int64_t maxJs = 0, maxDraw = 0, maxPrepare = 0;
	unsigned drew = 0;
#endif
	void drawOverlay()
	{
#ifdef ACT_PROBE
		auto start = stamp();
#endif
		auto &batch = overlay.batch;
		for (unsigned i = 0; i < batch.count; ++i) {
			auto &o = batch.ops[i];
			if (o.kind == Kind::Image)
				draw(overlay.images[o.id], o.r, &o.transform);
			if (o.kind == Kind::Video && manual && visible)
				draw(gs_texrender_get_texture(visible->image), o.r, &o.transform);
			if (o.kind == Kind::Text && o.text[0]) {
				auto t = overlay.labels[i].texture;
				draw(t, {o.r.x, o.r.y, float(gs_texture_get_width(t)), float(gs_texture_get_height(t))},
				     &o.transform);
			}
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
	// Swap references, not textures or CPU masks. A single outstanding request
	// leaves at least one reusable slot besides the previous and visible frames.
	Frame *slots[4] = {&frames[0], &frames[1], &frames[2], &frames[3]};
	Frame &frameFor(uint64_t number) const { return *slots[number % 4]; }
	Frame &captureTarget()
	{
		auto &slot = slots[tick % 4];
		if (slot == visible) {
			uint64_t pending = client ? client->inflight() : 0;
#ifdef ACT_PROBE
			if (channel)
				pending = channel->pending;
#endif
			for (auto &candidate : slots) {
				if (candidate == visible || candidate->frame == tick - 1 ||
				    (pending && candidate->frame == pending))
					continue;
				std::swap(slot, candidate);
				break;
			}
		}
		return *slot;
	}
	Frame *visible = nullptr;
	std::atomic<unsigned> canvasW{width}, canvasH{height};
	std::unique_ptr<Client> client;
	enum class Stage { Idle, Loading, Starting, Playing, Stopping };
	Stage stage = Stage::Idle;
	std::string path, uuid, audioUuid;
	std::unique_ptr<AudioInput> meter;
	Levels measure() { return meter ? meter->take() : Levels{}; }
	enum class Command { None, Start, Stop, Reload };
	std::atomic<Command> command{Command::None};
	std::mutex infoLock;
	std::string inputId, audioId;
	bool manual = false;
	bool unsupported = false;
	bool loadError = false, queuedRun = false;
	void publish(unsigned value, bool error = false)
	{
		{
			std::lock_guard guard(infoLock);
			if (error) {
				inputId.clear();
				audioId.clear();
			}
			unsupported = error && client && client->unsupported;
			loadError = error;
			status = value;
		}
		obs_source_update_properties(owner);
	}
	bool wantsRun = false;
	std::unique_ptr<obs_data_t, decltype(&obs_data_release)> queued{nullptr, obs_data_release};
	std::future<std::unique_ptr<Client>> loading;
	std::atomic<unsigned> status{6};
	unsigned completed = 0;
	uint64_t submitted = 0;
	bool stopping = false;
	static std::unique_ptr<Client> launch(std::string file, std::string bin, uint64_t gen)
	{
		try {
			std::ifstream in(std::filesystem::u8path(file), std::ios::binary | std::ios::ate);
			if (!in || in.tellg() <= 0 || in.tellg() >= std::streamoff(packageCapacity)) {
				blog(LOG_WARNING, "Broadcasteract session=%llu cannot open game ZIP or invalid size", gen);
				return {};
			}
			std::string bytes(size_t(in.tellg()), '\0');
			in.seekg(0);
			if (!in.read(bytes.data(), bytes.size())) {
				blog(LOG_WARNING, "Broadcasteract session=%llu game ZIP read failed", gen);
				return {};
			}
			// The first GDI+ font lookup can stall the OBS video thread for several frames.
			static std::once_flag prepareFont;
			std::call_once(prepareFont, [] {
				Op label{};
				label.r.w = 24;
				strcpy_s(label.text, "0");
				Overlay::raster(label, false);
			});
			auto c = std::make_unique<Client>();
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
	void endRun(unsigned reason)
	{
		meter.reset();
		bool loadFailed = stage == Stage::Loading && reason == 3;
		sound.stop();
		overlay.clear();
		stage = Stage::Idle;
		publish(reason, loadFailed);
#ifdef ACT_PROBE
		if (client && timeline)
			client->snapshot(timeline->worker);
#endif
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
#ifdef ACT_PROBE
		if (timeline && stage == Stage::Playing && client->busy() && input) {
			row()->input = client->inflight();
			row()->slot = frameFor(row()->input).frame;
		}
#endif
		auto p = client->poll(3000);
#ifdef ACT_PROBE
		if (timeline && row()->input) {
			row()->check = client->waitStart;
			row()->checked = client->waitEnd;
			row()->status = int(p);
		}
#endif
		if (p == Poll::Failed) {
			const char *operation = stage == Stage::Loading ? "load" : stage == Stage::Starting ? "start" :
						stage == Stage::Stopping ? "stop" : "update";
			blog(LOG_WARNING, "Broadcasteract session=%llu operation=%s failed=%s detail=%s",
			     session, operation, client->failureReason, client->detail);
			if (client->result.failure == Failure::Png) {
				const auto &error = client->result.imageError;
				blog(LOG_WARNING, "Broadcasteract session=%llu wic=%s hr=0x%08x", session, error.name(),
				     unsigned(error.hr));
			}
			endRun(3);
			return;
		}
		if (p == Poll::Pending) {
			if (stage == Stage::Playing && input && tick - submitted >= 4) {
				blog(LOG_WARNING, "Broadcasteract session=%llu pending frame=%llu age=%llu elapsed_ms=%.3f",
				     session, submitted, tick - submitted, client->elapsedMs());
				endRun(3);
			}
			return;
		}
		if (stage == Stage::Stopping) {
			endRun(0);
			return;
		}
		if (stage == Stage::Loading) {
			auto &r = client->result;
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
			publish(2);
			blog(LOG_INFO, "Broadcasteract running %ux%u input=%d", canvasW.load(), canvasH.load(),
			     int(input != nullptr));
		} else if (p == Poll::Applied && !stopping) {
			if (input) {
				auto &frame = frameFor(submitted);
				if (frame.frame != submitted || tick - submitted >= 4) {
					blog(LOG_WARNING, "Broadcasteract session=%llu expired frame=%llu slot=%llu age=%llu elapsed_ms=%.3f",
					     session, submitted, frame.frame, tick - submitted, client->elapsedMs());
					endRun(3);
					return;
				}
				visible = &frame;
			}
			auto &batch = client->result.batch;
			obs_enter_graphics();
#ifdef ACT_PROBE
			auto beginPrepare = stamp();
			maxJs = (std::max)(maxJs, client->result.jsTicks);
#endif
			bool ok = overlay.prepare(batch, *client->bank);
#ifdef ACT_PROBE
			maxPrepare = (std::max)(maxPrepare, stamp() - beginPrepare);
#endif
			obs_leave_graphics();
			if (!ok || !sound.play(batch, *client->bank)) {
				blog(LOG_WARNING, "Broadcasteract session=%llu output=%s frame=%llu", session,
				     ok ? "audio" : "overlay", submitted);
				endRun(3);
				return;
			}
			++completed;
#ifdef ACT_PROBE
			if (timeline)
				row()->applied = completed;
			if (observe)
				observe();
			else if (holdUntil && input) {
				++ages[tick - submitted];
				aligned &= visible && visible->frame == submitted && submitted > previousFrame &&
					   overlay.batch.count && overlay.batch.ops[0].r.x == float(completed);
				previousFrame = submitted;
			}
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
	unsigned holdUntil = 0, ages[4]{};
	bool aligned = true;
	uint64_t previousFrame = 0;
	unsigned captures = 0, repeats = 0, invalid = 0;
	void (*present)(const Frame &, double, double) = nullptr;
#endif
	explicit Game(obs_source_t *s) : owner(s) {}
	void reset()
	{
		++generation;
		cadence = {};
		video = {};
		visible = nullptr;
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
		if (reducer) {
			obs_enter_graphics();
			gs_effect_destroy(reducer);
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
			if (loading.valid() && loading.wait_for(std::chrono::seconds(0)) != std::future_status::ready) {
				queuedRun = run;
				queued.reset(obs_data_create());
				obs_data_apply(queued.get(), settings);
				status = 5;
				return;
			}
			queued.reset();
			if (!run && stage == Stage::Playing && file == path && selected == uuid) {
				if (meter && soundId != audioUuid) {
					audioUuid = soundId;
					meter->attach(owner, audioUuid);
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
			if (path.empty()) {
				publish(6);
				return;
			}
			++session;
			stage = Stage::Loading;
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
#ifdef ACT_PROBE
		if (timeline) {
			*row() = {};
			row()->tick = tick;
			row()->generation = session;
			row()->start = stamp();
		}
#endif
		auto cmd = command.exchange(Command::None);
		if (cmd != Command::None) {
			if (cmd == Command::Stop) {
				sound.stop();
				queuedRun = false;
				wantsRun = false;
				if (stage == Stage::Playing || stage == Stage::Starting)
					stopping = true;
			} else if (cmd == Command::Reload || (stage != Stage::Playing && stage != Stage::Starting)) {
				auto s = obs_source_get_settings(owner);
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
		if (!video.fps_num && !obs_get_video_info(&video))
			return false;
		f.update = cadence.due(obs_get_video_frame_time(), video.fps_num, video.fps_den);
#ifdef ACT_PROBE
		if (channel && !channel->probe)
			f.update = true;
#endif
		if (!f.stage)
			f.stage = gs_stagesurface_create(cols, rows, GS_RGBA);
		if (!f.stage || !begin(f.image, w, h))
			return false;
#ifdef ACT_PROBE
		f.captured = stamp();
		if (timeline)
			row()->capture = f.captured;
		++captures;
#endif
		obs_source_video_render(source);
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
		f.rect = Rect::fit(w, h, canvasW.load(), canvasH.load());
		f.frame = tick;
#ifdef ACT_PROBE
		if (timeline)
			row()->captured = stamp();
#endif
		return true;
	}
	bool read(Frame &f)
	{
		uint8_t *p = nullptr;
		uint32_t stride = 0;
#ifdef ACT_PROBE
		auto start = stamp();
#endif
		if (!gs_stagesurface_map(f.stage, &p, &stride))
			return false;
#ifdef ACT_PROBE
		f.mapMs = ms(stamp() - start);
#endif
		for (unsigned y = 0; y < rows; y++)
			for (unsigned x = 0; x < cols; x++)
				f.mask[y * cols + x] = p[y * stride + x * 4 + 3];
		gs_stagesurface_unmap(f.stage);
#ifdef ACT_PROBE
		f.ready = stamp();
		if (timeline) {
			row()->read = start;
			row()->ready = f.ready;
		}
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
			auto &current = captureTarget();
			if (!capture(current, w, h, source)) {
				if (client) {
					blog(LOG_WARNING, "Broadcasteract session=%llu capture failed frame=%llu", session, tick);
					endRun(3);
					return;
				}
				reset();
				return;
			}
			auto &prev = frameFor(tick - 1);
#ifdef ACT_PROBE
			if (channel) {
				Packet reply{};
				if (channel->read(reply, tick) && reply.replyGeneration == generation) {
					auto &f = frameFor(reply.replyFrame);
					if (channel->appliedRun != generation) {
						channel->appliedRun = generation;
						channel->applied = 0;
					}
					auto trace = channel->find(reply.replyFrame);
					if (f.frame != reply.replyFrame) {
						if (trace)
							trace->end = "expired";
						channel->halted = true;
					} else if (reply.counter == channel->applied + 1 &&
						   (channel->probe ? reply.value == f.rect.at(f.mask, 258, 270)
								   : f.mask == reply.result)) {
						++channel->applied;
						if (trace) {
							trace->end = "shown";
							trace->shown = stamp();
						}
						visible = &f;
						if (present)
							present(f, ms(reply.finished - channel->sent),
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
			if (prev.frame && prev.frame == tick - 1 && prev.update && read(prev)) {
				if (client) {
					if (!client->busy()) {
						submitted = prev.frame;
#ifdef ACT_PROBE
						if (timeline)
							client->enableTrace();
#endif
						if (!client->submit(Action::Update, session, submitted, &prev.mask,
								    prev.rect, {}, measure())) {
							blog(LOG_WARNING, "Broadcasteract session=%llu send-update failed frame=%llu",
							     session, submitted);
							endRun(3);
							return;
						}
#ifdef ACT_PROBE
						if (timeline) {
							row()->submit = submitted;
							row()->sent = client->sendTime();
						}
#endif
					}
				} else

#ifdef ACT_PROBE
					if (channel) {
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
			auto &fresh = frameFor(tick);
			if (fresh.frame == tick && fresh.image)
				draw(gs_texrender_get_texture(fresh.image), fresh.rect);
		}
		if (!manual && visible && !obs_source_removed(source))
			draw(gs_texrender_get_texture(visible->image), visible->rect);
		if (visible && !obs_source_removed(source))
			drawOverlay();
	}
};
} // namespace act
