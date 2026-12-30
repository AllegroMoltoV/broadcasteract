// SPDX-License-Identifier: GPL-2.0-or-later
#define NOMINMAX
#include "sweep.hpp"
#include "api2.hpp"
#include <obs-frontend-api.h>
#include <psapi.h>
#include <pdh.h>
#include <thread>
#include <fstream>
#include <filesystem>
#include <functional>
#include <cmath>
#include <sstream>
#include <optional>
#include <QComboBox>
#include <QDockWidget>
#include <QSlider>
namespace act {
namespace {
std::thread test;
std::filesystem::path dir;
struct Fixture {
	unsigned w = 1280, h = 720, x = 211;
	bool moving = true;
	bool ageNextInput = false;
	uint64_t agedFrame = 0;
	unsigned span = 0;
	float opacity = 1;
	unsigned renders = 0;
	void render()
	{
		++renders;
		auto effect = obs_get_base_effect(OBS_EFFECT_SOLID);
		vec4 color;
		vec4_set(&color, .9f, .25f, .08f, opacity);
		gs_effect_set_vec4(gs_effect_get_param_by_name(effect, "color"), &color);
		gs_matrix_push();
		gs_matrix_translate3f(float(x), float(h / 4), 0);
		while (gs_effect_loop(effect, "Solid"))
			gs_draw_sprite(nullptr, 0, span ? span : w / 4, h / 2);
		gs_matrix_pop();
	}
};
void graphics(std::function<void()> fn)
{
	obs_queue_task(OBS_TASK_GRAPHICS, [](void *p) { (*static_cast<std::function<void()> *>(p))(); }, &fn, true);
}
struct Sample {
	uint64_t frame;
	double map, mask, child, receive, display, edge;
	unsigned errors;
};
std::vector<Sample> samples;
Game *game;
Fixture *fixture;
void record(const Frame &f, double child, double receive)
{
	auto t = stamp();
	unsigned x = 5 + 8 * unsigned(f.frame % 115), w = fixture->w, h = fixture->h;
	unsigned first = cols, last = 0, errors = 0;
	for (unsigned j = 0; j < rows; j++) {
		for (unsigned i = 0; i < cols; i++) {
			double u = (i + .5) * w / cols, v = (j + .5) * h / rows;
			bool predicted = u >= x && u < x + w / 4 && v >= h / 4 && v < h / 4 + h / 2;
			bool hit = f.mask[j * cols + i] >= 128;
			if (hit != predicted) {
				if (!errors && samples.empty())
					blog(LOG_INFO, "ACT grid error i=%u j=%u alpha=%u expected=%d", i, j,
					     unsigned(f.mask[j * cols + i]), int(predicted));
				++errors;
			}
			if (hit && j == rows / 2) {
				first = std::min(first, i);
				last = i + 1;
			}
		}
	}
	double edge = std::max(std::abs(double(first) / cols - double(x) / w),
			       std::abs(double(last) / cols - double(x + w / 4) / w)) *
		      f.rect.w;
	samples.push_back(
		{f.frame, f.mapMs, ms(f.ready - f.captured), child, receive, ms(t - f.captured), edge, errors});
}
void check(bool ok, const char *name)
{
	blog(ok ? LOG_INFO : LOG_ERROR, "ACT %s %s", ok ? "PASS" : "FAIL", name);
}
void setInput(obs_source_t *s, bool run = true)
{
	auto d = obs_data_create();
	obs_data_set_bool(d, "running", run);
	obs_data_set_string(d, "input", obs_source_get_uuid(s));
	game->assign(d);
	obs_data_release(d);
}
void snapshot(const char *name)
{
	auto f = game->visible;
	if (!f) {
		check(false, "snapshot missing");
		return;
	}
	obs_enter_graphics();
	gs_texrender_t *out = nullptr;
	auto stage = gs_stagesurface_create(width, height, GS_RGBA);
	if (stage && begin(out, width, height)) {
		obs_source_video_render(game->owner);
		gs_texrender_end(out);
		gs_stage_texture(stage, gs_texrender_get_texture(out));
		uint8_t *data;
		uint32_t stride;
		if (gs_stagesurface_map(stage, &data, &stride)) {
			std::ofstream rgb(dir / (std::string(name) + ".ppm"), std::ios::binary);
			rgb << "P6\n" << width * 2 << " " << height << "\n255\n";
			std::vector<uint8_t> row(width * 6);
			unsigned mismatch = 0, outside = 0, fg = 0, over = 0, padding = 0;
			auto r = f->rect;
			for (unsigned y = 0; y < height; y++) {
				for (unsigned x = 0; x < width; x++) {
					const uint8_t *p = &data[y * stride + x * 4];
					for (unsigned c = 0; c < 3; c++)
						row[x * 3 + c] = p[c];
					bool a = p[3] >= 128, b = r.at(f->mask, x + .5f, y + .5f) >= 128;
					if ((a || b) && (x + .5 < r.x || x + .5 >= r.x + r.w || y + .5 < r.y ||
							 y + .5 >= r.y + r.h))
						++padding;
					fg += a;
					over += b;
					if (a != b) {
						++mismatch;
						bool adjacent = false;
						for (int j = -1; j <= 1; j++)
							for (int i = -1; i <= 1; i++)
								adjacent |= (r.at(f->mask, x + .5f + i * r.w / cols,
										  y + .5f + j * r.h / rows) >= 128) ==
									    a;
						if (!adjacent)
							++outside;
					}
					auto m = &row[(width + x) * 3];
					m[0] = a && !b ? 255 : 0;
					m[1] = b ? 236 : 0;
					m[2] = b && !a ? 255 : b ? 170 : 0;
				}
				rgb.write(reinterpret_cast<char *>(row.data()), row.size());
			}
			gs_stagesurface_unmap(stage);
			blog(LOG_INFO, "ACT image %s fg=%u mask=%u diff=%u outside=%u rect=%.2f,%.2f,%.2f,%.2f", name,
			     fg, over, mismatch, outside, r.x, r.y, r.w, r.h);
			blog(LOG_INFO, "ACT padding %s %u", name, padding);
			check(fg && over && !outside && rgb.good() && (std::string(name) != "portrait" || !padding),
			      name);
		} else
			check(false, "snapshot map");
	} else
		check(false, "snapshot render");
	if (stage)
		gs_stagesurface_destroy(stage);
	if (out)
		gs_texrender_destroy(out);
	obs_leave_graphics();
}
struct GPU {
	PDH_HQUERY q = nullptr;
	PDH_HCOUNTER c = nullptr;
	GPU()
	{
		if (PdhOpenQueryW(nullptr, 0, &q) == ERROR_SUCCESS &&
		    PdhAddEnglishCounterW(q, L"\\GPU Engine(*)\\Utilization Percentage", 0, &c) == ERROR_SUCCESS)
			PdhCollectQueryData(q);
	}
	~GPU()
	{
		if (q)
			PdhCloseQuery(q);
	}
	double get()
	{
		if (!c || PdhCollectQueryData(q) != ERROR_SUCCESS)
			return -1;
		DWORD size = 0, n = 0;
		PdhGetFormattedCounterArrayW(c, PDH_FMT_DOUBLE, &size, &n, nullptr);
		if (!size)
			return -1;
		std::vector<unsigned char> buf(size);
		auto data = reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W *>(buf.data());
		if (PdhGetFormattedCounterArrayW(c, PDH_FMT_DOUBLE, &size, &n, data) != ERROR_SUCCESS)
			return -1;
		double peak = -1;
		auto prefix = L"pid_" + std::to_wstring(GetCurrentProcessId()) + L"_";
		for (DWORD i = 0; i < n; i++) {
			std::wstring name = data[i].szName;
			if (name.find(prefix) == 0 && name.find(L"engtype_3D") != std::wstring::npos &&
			    data[i].FmtValue.CStatus <= 1)
				peak = std::max(peak, data[i].FmtValue.doubleValue);
		}
		return peak;
	}
};
double cpu()
{
	FILETIME a, b, k, u;
	GetProcessTimes(GetCurrentProcess(), &a, &b, &k, &u);
	auto read = [](FILETIME f) {
		return (f.dwHighDateTime * 4294967296. + f.dwLowDateTime) * 1.e-4;
	};
	return read(k) + read(u);
}
void measure(const char *name)
{
	Sleep(1050);
	GPU gpu;
	unsigned cap = 0, draws = 0;
	graphics([&] {
		samples.clear();
		cap = game ? game->captures : 0;
		draws = fixture->renders;
	});
	auto frame = obs_get_total_frames(), lag = obs_get_lagged_frames();
	auto start = stamp();
	auto cost = cpu();
	double render = 0;
	for (int i = 0; i < 4; i++) {
		Sleep(1000);
		render += obs_get_average_frame_time_ns() / 4.e6;
	}
	auto elapsed = ms(stamp() - start);
	auto load = (cpu() - cost) * 100 / elapsed / GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
	unsigned total = obs_get_total_frames() - frame, dropped = obs_get_lagged_frames() - lag;
	PROCESS_MEMORY_COUNTERS mem{};
	GetProcessMemoryInfo(GetCurrentProcess(), &mem, sizeof mem);
	std::vector<Sample> data;
	graphics([&] {
		data = samples;
		cap = (game ? game->captures : 0) - cap;
		draws = fixture->renders - draws;
	});
	auto utilization = gpu.get();
	blog(LOG_INFO,
	     "ACT perf %s time=%.1f fps=%.2f frames=%u lag=%u cpu=%.3f gpu=%.3f mem=%.2f render=%.3f draws=%u capture=%u samples=%zu",
	     name, elapsed, obs_get_active_fps(), total, dropped, load, utilization, mem.WorkingSetSize / 1048576.,
	     render, draws, cap, data.size());
	if (std::string(name) == "precision") {
		check(draws == cap && cap > 0, "precision");
		return;
	}
	std::ofstream csv(dir / (std::string(name) + ".csv"));
	csv << "id,map_ms,mask_ms,worker_ms,receive_ms,display_ms,edge_px,errors\n";
	bool good = true;
	for (auto &s : data) {
		csv << s.frame << ',' << s.map << ',' << s.mask << ',' << s.child << ',' << s.receive << ','
		    << s.display << ',' << s.edge << ',' << s.errors << '\n';
		if (s.errors || s.edge > width / (2. * cols) + .01)
			good = false;
	}
	bool active = std::string(name) == "active" || std::string(name) == "worker";
	check(good && draws > 0 && (active ? (draws == cap && !data.empty()) : cap == 0), name);
}
#include "music-probe.hpp"
#include "extended.hpp"
#include "dodge.hpp"
void run()
{
	// Keep a per-run trace independent of OBS log buffering and shutdown.
	wchar_t path[MAX_PATH]{};
	auto length = GetEnvironmentVariableW(L"ACT_PROBE_TRACE", path, MAX_PATH);
	std::ofstream trace;
	if (length && length < MAX_PATH)
		trace.open(std::filesystem::path(path));
	blog(LOG_INFO, "ACT probe pid=%lu", GetCurrentProcessId());
	trace << "start " << GetCurrentProcessId() << std::endl;
	HWND hwnd = nullptr;
	obs_queue_task(
		OBS_TASK_UI, [](void *p) { *static_cast<HWND *>(p) = (HWND)obs_frontend_get_main_window_handle(); },
		&hwnd, true);
	Sleep(800);
	auto input = obs_source_create("act_fixture", "Mask input", nullptr, nullptr);
	auto scene = obs_scene_create("Mask probe");
	auto root = obs_scene_get_source(scene);
	auto original = obs_scene_add(scene, input);
	obs_set_output_source(1, root);
	bool extra = GetEnvironmentVariableW(L"ACT_EXTENDED", nullptr, 0) != 0;
	bool packages = GetEnvironmentVariableW(L"ACT_PACKAGES", nullptr, 0) != 0;
	bool dodge = GetEnvironmentVariableW(L"ACT_DODGE", nullptr, 0) != 0;
	bool music = GetEnvironmentVariableW(L"ACT_MUSIC", nullptr, 0) != 0;
	if (!extra && !packages && !dodge && !music)
		measure("baseline");
	auto source = obs_source_create("broadcasteract", "Mask game", nullptr, nullptr);
	auto item = obs_scene_add(scene, source);
	graphics([&] { game = static_cast<Game *>(obs_obj_get_data(source)); });
	if (music) {
		musicProbe(source, scene);
	} else if (dodge) {
		dodgeTests(source, input, trace);
	} else if (packages) {
		{
			constexpr unsigned stride = cols * 4 + 12;
			std::vector<uint8_t> pixels(1 + rows * stride, 0xA5);
			auto mask = std::make_unique<Mask>();
			for (unsigned i = 0; i < mask->size(); ++i)
				pixels[1 + (i / cols) * stride + (i % cols) * 4 + 3] = uint8_t(i);
			extractAlpha(*mask, pixels.data() + 1, stride);
			bool exact = true;
			for (unsigned i = 0; i < mask->size(); ++i)
				exact &= (*mask)[i] == uint8_t(i);
			check(exact, "all alpha bytes with unaligned padded rows");
		}
		auto click = [&](const char *id) {
			game->request(id);
		};
		auto play = [&](const char *name, bool bind, unsigned expected, unsigned count, unsigned width) {
			auto settings = obs_data_create();
			obs_data_set_string(settings, "package", (dir / name).u8string().c_str());
			obs_data_set_string(settings, "input", bind ? obs_source_get_uuid(input) : "");

			uint64_t before = 0;
			graphics([&] { before = game->session; });
			obs_source_update(source, settings);
			click("start");
			obs_data_release(settings);
			bool done = false;
			for (int k = 0; k < 100 && !done; ++k) {
				Sleep(50);
				graphics([&] {
					done = game->session > before && game->command == Game::Command::None &&
					       game->stage == Game::Stage::Idle;
				});
			}
			graphics([&] {
				check(done && game->status == expected && game->completed == count &&
					      (!width || obs_source_get_width(source) == width) && !game->client &&
					      (bind && expected == 0 ? OBSGetStrongRef(game->input) == input
								     : !game->input),
				      name);
			});
		};
		for (auto name : {"zip8388608.bactgame", "wide.bactgame",      "assets.bactgame",   "rate_low.bactgame",  "rate_high.bactgame",
				  "filename.bactgame",   "text.bactgame",      "coord.bactgame",    "font.bactgame",      "surface.bactgame",
				  "heap.bactgame",       "stack.bactgame",     "id_over.bactgame",  "height.bactgame",    "width.bactgame",
				  "pcm_over.bactgame",   "aggregate.bactgame", "absolute.bactgame", "collision.bactgame", "many.bactgame",
				  "voices.bactgame",     "invalid.bactgame",   "oversize.bactgame", "link.bactgame",      "traversal.bactgame",
				  "duplicate.bactgame",  "exception.bactgame", "tail.bactgame", "outer.bactgame"})
			play(name, false, 3, 0, 0);
		for (auto name : {"legacy1.bactgame", "legacy2.bactgame"}) {
			play(name, true, 3, 0, 0);
			auto saved = obs_source_get_settings(source);
			auto props = obs_source_properties(source);
			const auto message = obs_property_description(obs_properties_get(props, "status"));
			check((dir / name).u8string() == obs_data_get_string(saved, "package") &&
				      !strcmp(obs_data_get_string(saved, "input"), obs_source_get_uuid(input)) &&
				      message && strstr(message, "v0.2.2"),
			      "unsupported version retains assignments and identifies compatible plugin");
			obs_properties_destroy(props);
			obs_data_release(saved);
		}
		for (auto name : {"solo.zip", "solo.bactgame.zip"}) {
			std::filesystem::copy_file(dir / "solo.bactgame", dir / name,
						   std::filesystem::copy_options::overwrite_existing);
			play(name, false, 7, 0, 0);
		}
		play("solo.BACTGAME", false, 0, 5, 640);
		play("video.bactgame", false, 4, 0, 1280);
		play("video.bactgame", true, 0, 5, 1280);
		auto properties = obs_source_properties(source);
		auto list = obs_properties_get(properties, "input");
		bool valid = obs_property_visible(list) &&
			     std::string(obs_property_description(list)).find("player") != std::string::npos;
		for (size_t j = 0; j < obs_property_list_item_count(list); ++j)
			if (std::string(obs_property_list_item_string(list, j)) == obs_source_get_uuid(source))
				valid = false;
		check(valid, "declared input excludes self");
		obs_properties_destroy(properties);
		auto settings = obs_data_create();
		obs_data_set_string(settings, "package", (dir / "loop.bactgame").u8string().c_str());
		obs_source_update(source, settings);
		obs_data_release(settings);
		auto waitStatus = [&](unsigned status) {
			for (int j = 0; j < 100; ++j) {
				Sleep(50);
				if (game->status == status && game->command == Game::Command::None)
					return true;
			}
			return false;
		};
		check(waitStatus(1), "inspect without starting");
		properties = obs_source_properties(source);
		check(!obs_property_visible(obs_properties_get(properties, "input")), "hide unused input");
		obs_properties_destroy(properties);
		click("start");
		check(waitStatus(2), "start button");
		auto selectPackage = [&](const char *name) {
			auto selection = obs_data_create();
			obs_data_set_string(selection, "package", (dir / name).u8string().c_str());
			obs_source_update(source, selection);
			obs_data_release(selection);
		};
		selectPackage("solo.zip");
		check(waitStatus(7), "reject ZIP during play");
		auto retained = obs_source_get_settings(source);
		check(!strcmp(obs_data_get_string(retained, "input"), obs_source_get_uuid(input)),
		      "ZIP rejection retains input");
		obs_data_release(retained);
		selectPackage("audio-only.bactgame");
		check(waitStatus(1) && game->dock->audioUnassigned, "audio only without assignment");
		click("start");
		check(waitStatus(2) && game->dock->audioUnassigned, "audio only starts without assignment");
		selectPackage("loop.bactgame");
		check(waitStatus(1) && !game->dock->audioUnassigned, "clear reminder for game without inputs");
		click("start");
		check(waitStatus(2), "recover after rejecting ZIP during play");
		click("stop");
		check(waitStatus(0), "stop button");
		std::filesystem::copy_file(dir / "video.bactgame", dir / "loop.bactgame",
					   std::filesystem::copy_options::overwrite_existing);
		click("reload");
		check(waitStatus(1) && obs_source_get_width(source) == 1280, "reload replaced package");
		auto setPlayer = [&](obs_source_t *src) {
			auto data = obs_data_create();
			obs_data_set_string(data, "package", (dir / "player.bactgame").u8string().c_str());
			obs_data_set_string(data, "input", obs_source_get_uuid(src));
			obs_source_update(source, data);
			obs_data_release(data);
			Sleep(300);
			click("start");
			check(waitStatus(2), "player start");
			Sleep(240);
		};
		graphics([&] {
			fixture->moving = false;
			fixture->x = 208;
		});
		testApi3(game, source, input, (dir / "combined.bactgame").u8string(), check, graphics, click, waitStatus, trace);
		graphics([&] { fixture->moving = true; });
		play("zip8388607.bactgame", false, 0, 1, 1280);
		play("edge.bactgame", false, 0, 2, 8192);
		play("id_max.bactgame", true, 0, 2, 8192);
		play("pixels.bactgame", false, 0, 1, 1280);
		play("pcm.bactgame", false, 0, 1, 1280);
		play("limit.bactgame", false, 0, 2, 1280);
		static_assert(FixedStep::videoBudget(10000000, 30, 1) == 1333333);
		static_assert(FixedStep::videoBudget(10000000, 60, 1) == 1333333);
		static_assert(FixedStep::videoBudget(10000000, 15, 1) == 2333333);
		static_assert(FixedStep::videoBudget(10000000, 30000, 1001) == 1334333);
		obs_video_info info{};
		obs_get_video_info(&info);
		// Parent poll delay, worker delay and synthetic commit clock are independent.
		auto timing = [&](unsigned age, unsigned delay, std::optional<int> offset, bool stop, unsigned repeats = 1) {
			auto initial = game->sound.published.load();
			uint64_t lastFrame = 0;
			bool aligned = true;
			graphics([&] {
				game->holdUntil = age;
				game->delayMs = delay;
				game->delayCount = repeats;
				fixture->ageNextInput = repeats > 1;
				fixture->agedFrame = 0;
				if (offset)
					game->commitClock = [offset, &aligned](const Frame &f) {
						const auto now = f.captured + f.budget + *offset;
						// Check this boundary independently of delays before the synthetic clock.
						aligned &= f.expired(now) == (*offset > 0);
						return now;
					};
				game->observe = [&] {
					auto f = game->visible;
					aligned &= f && f->frame == game->submitted && f->frame > lastFrame &&
						   game->tick - f->frame >= age;
					if (game->completed == 10)
						aligned &= !game->overlay.count;
					else
						aligned &= game->overlay.count && game->overlay.draws[0].rect.x == float(game->completed);
					if (offset && *offset > 0)
						aligned &= game->late;
					if (repeats > 1 && f) {
						aligned &= fixture->agedFrame && f->frame > fixture->agedFrame;
						blog(LOG_INFO, "ACT recovery update=%u frame=%llu age=%llu elapsed_ms=%.4f",
						     game->completed, f->frame, game->tick - f->frame, ms(stamp() - f->captured));
						if (game->completed <= repeats)
							aligned &= ms(stamp() - f->captured) >= delay;
					}
					lastFrame = game->submitted;
					// The fixture moves every capture. Check both edges after slot reuse.
					float x = float(5 + 8 * (lastFrame % 115));
					if (f)
						aligned &= f->rect.at(f->mask, x + 8, 360) >= 128 &&
							   f->rect.at(f->mask, x + 328, 360) < 128;
				};
			});
			play("timing.bactgame", true, stop ? 3 : 0, stop ? 0 : 10, 1280);
			graphics([&] {
				auto sounds = game->sound.published.load() - initial;
				blog(LOG_INFO, "ACT timing age=%u worker=%u synthetic=%d offset=%d sounds=%llu", age,
				     delay, int(offset.has_value()), offset.value_or(0), (unsigned long long)sounds);
				check(aligned && sounds == (stop ? 0 : 1), "aligned delayed output");
				game->observe = {};
				game->commitClock = {};
				game->holdUntil = game->delayMs = 0;
				game->delayCount = 1;
				fixture->ageNextInput = false;
			});
		};
		timing(3, 0, {}, false);
		if (info.fps_num >= 60 * info.fps_den)
			timing(5, 0, {}, false);
		timing(2, 40, {}, false, 5);
		// Let the worker reply normally, but defer the first poll past the video budget.
		const auto interval = clockHz() * info.fps_den / info.fps_num;
		const auto budget = FixedStep::videoBudget(clockHz(), info.fps_num, info.fps_den);
		timing(unsigned(budget / interval) + 2, 0, {}, false);
		timing(2, 300, {}, false);
		for (int offset : {-1, 0, 1})
			timing(2, 0, offset, false);
		if (info.fps_num == 30 * info.fps_den) {
			timing(2, 3300, {}, true);
			timing(100, 0, {}, true);
		}
		{
			Soundboard board;
			auto bank = std::make_unique<LocalBank>();
			bank->data = std::make_unique<uint8_t[]>(4 * AUDIO_OUTPUT_FRAMES);
			bank->items[0] = {Kind::Sound, 0, 4 * AUDIO_OUTPUT_FRAMES, 48000, 1};
			Batch b{};
			b.count = maxVoices;
			for (auto &o : b.ops)
				o.kind = Kind::Sound;
			check(board.play(b, *bank), "fill audio slots");
			b.count = 1;
			check(!board.play(b, *bank) && board.published == maxVoices, "overflow before mix");
			board.stop();
			memset(bank->data.get(), 32, 4 * AUDIO_OUTPUT_FRAMES);
			float samples[AUDIO_OUTPUT_FRAMES]{};
			audio_output_data out{};
			out.data[0] = samples;
			uint64_t ts = 0;
			check(board.play(b, *bank) && board.mix(&ts, &out, 1, 48000) && samples[0] == 8224.f / 32768,
			      "restart before mix");
			board.stop();
			check(!board.mix(&ts, &out, 1, 48000), "discard stopped audio");
		}
		auto queueDuringLoad = [&](const char *last) {
			graphics([&] {
				std::promise<std::unique_ptr<Client>> pending;
				game->loading = pending.get_future();
				game->stage = Game::Stage::Loading;
				game->status = 5;
				auto data = obs_data_create();
				for (auto file : {"video.bactgame", last}) {
					obs_data_set_string(data, "package", (dir / file).u8string().c_str());
					game->assign(data);
				}
				obs_data_release(data);
				pending.set_value(nullptr);
			});
		};
		queueDuringLoad("solo.zip");
		check(waitStatus(7), "reject ZIP selected during loading");
		queueDuringLoad("solo.bactgame");
		check(waitStatus(1) && obs_source_get_width(source) == 640, "latest queued package");
		graphics([&] { game->maxJs = game->maxDraw = game->maxPrepare = game->drew = 0; });
		{
			auto avatar = obs_scene_create("Avatar setup");
			auto sceneSource = obs_scene_get_source(avatar);
			auto placement = obs_scene_add(avatar, input);
			vec2 pos{600.f, 300.f}, scale{.5f, .5f};
			obs_sceneitem_set_pos(placement, &pos);
			obs_sceneitem_set_scale(placement, &scale);
			graphics([&] {
				fixture->moving = false;
				fixture->x = 208;
			});
			auto data = obs_data_create();
			obs_data_set_string(data, "package", (dir / "player.bactgame").u8string().c_str());
			obs_data_set_string(data, "input", obs_source_get_uuid(sceneSource));
			obs_source_update(source, data);
			obs_data_release(data);
			Sleep(400);
			auto props = obs_source_properties(source);
			auto menu = obs_properties_get(props, "input");
			bool offered = false, cycle = false;
			for (size_t j = 0; j < obs_property_list_item_count(menu); ++j) {
				std::string key = obs_property_list_item_string(menu, j);
				offered |= key == obs_source_get_uuid(sceneSource);
				cycle |= key == obs_source_get_uuid(root);
			}
			obs_properties_destroy(props);
			check(offered && !cycle, "scene list excludes parent");
			unsigned standby = 0;
			graphics([&] {
				standby = fixture->renders;
				check(game->status == 1 && !game->client &&
					      OBSGetStrongRef(game->input) == sceneSource &&
					      obs_source_showing(sceneSource) && !game->reduced,
				      "standby before start");
			});
			obs_sceneitem_set_visible(original, false);
			Sleep(200);
			graphics([&] {
				check(fixture->renders > standby && !game->completed,
				      "standby renders without updates");
			});
			for (int round = 0; round < 2; round++) {
				click("start");
				check(waitStatus(2), "scene start");
				Sleep(300);
				graphics([&] {
					auto v = game->visible;
					check(v && v->rect.at(v->mask, 522, 320) > 127 &&
						      v->rect.at(v->mask, 370, 320) < 128,
					      "scene transform matches mask");
				});
				click("stop");
				check(waitStatus(0), "scene stop");
				graphics([&] {
					check(!game->client && !game->visible && !game->reduced &&
						      obs_source_showing(sceneSource) &&
						      OBSGetStrongRef(game->input) == sceneSource,
					      "standby after stop");
				});
			}
			obs_sceneitem_set_visible(original, true);
			obs_source_remove(sceneSource);
			obs_scene_release(avatar);
			check(waitStatus(4), "idle scene removed");
			graphics([&] { fixture->moving = true; });
		}
		setPlayer(input);
		Handle prior;
		uint64_t previousSession = 0, oldEpoch = 0;
		graphics([&] {
			previousSession = game->session;
			oldEpoch = game->sound.epoch.load();
			if (game->client)
				DuplicateHandle(GetCurrentProcess(), game->client->process.h, GetCurrentProcess(),
						&prior.h, SYNCHRONIZE, FALSE, 0);
		});
		click("reload");
		bool resumed = false;
		for (int i = 0; i < 80 && !resumed; i++) {
			Sleep(40);
			graphics([&] {
				resumed = game->session > previousSession && game->stage == Game::Stage::Playing &&
					  game->visible && game->completed && game->sound.epoch.load() > oldEpoch;
			});
		}
		check(resumed && prior.h && WaitForSingleObject(prior.h, 1000) == WAIT_OBJECT_0,
		      "reload retires child");
		Sleep(1100);
		graphics([&] {
			auto peak = game->client ? game->client->peakBytes() : 0;
			blog(LOG_INFO,
			     "ACT budget updates=%u draws=%u jsMaxMs=%.5f prepareMaxMs=%.5f drawMaxMs=%.5f jobPeakBytes=%llu",
			     game->completed, game->drew, ms(game->maxJs), ms(game->maxPrepare), ms(game->maxDraw),
			     (unsigned long long)peak);
			check(peak && game->maxJs && game->maxPrepare && game->drew, "budget measured");
			oldEpoch = game->sound.epoch.load();
		});
		obs_set_output_source(1, nullptr);
		check(waitStatus(0), "scene exit stops");
		obs_set_output_source(1, root);
		Sleep(200);
		graphics([&] {
			check(game->status == 0 && !game->client && !game->visible && !game->overlay.count &&
				      game->sound.epoch.load() > oldEpoch,
			      "scene return idle");
		});
		click("start");
		check(waitStatus(2), "scene manual restart");
		Sleep(240);
		obs_source_set_name(input, "Renamed fixture");
		Sleep(150);
		graphics([&] {
			check(OBSGetStrongRef(game->input) == input && game->completed && game->visible,
			      "renamed input still rendered");
		});
		auto duplicate = obs_scene_add(scene, input);
		obs_sceneitem_remove(original);
		Sleep(160);
		check(game->status == 2, "second placement remains");
		obs_source_release(input);
		input = nullptr;
		obs_sceneitem_remove(duplicate);
		check(waitStatus(4), "removed input stopped");
		click("reload");
		check(waitStatus(4), "missing input after reload");
		auto other = obs_source_create("color_source_v3", "Renamed fixture", nullptr, nullptr);
		if (other) {
			click("start");
			Sleep(350);
			check(waitStatus(4), "same name cannot rebind");
			setPlayer(other);
			graphics([&] {
				check(OBSGetStrongRef(game->input) == other && game->visible, "replacement rendered");
			});
			click("stop");
			check(waitStatus(0), "replacement stopped");
			obs_source_release(other);
		} else
			check(false, "replacement created");
		struct Samples {
			float peak = 0;
			unsigned nonzero = 0;
		};
		auto collect = +[](void *p, size_t, audio_data *data) {
			auto &stats = *static_cast<Samples *>(p);
			auto x = reinterpret_cast<float *>(data->data[0]);
			for (unsigned j = 0; j < data->frames; ++j) {
				stats.peak = std::max(stats.peak, std::abs(x[j]));
				if (std::abs(x[j]) > 0.0001f)
					++stats.nonzero;
			}
		};
		for (auto file : {"media.bactgame", "double.bactgame"}) {
			auto config = obs_data_create();
			obs_data_set_string(config, "package", (dir / file).u8string().c_str());
			obs_source_update(source, config);
			obs_data_release(config);
			Sleep(350);
			Samples stats;
			obs_add_raw_audio_callback(0, nullptr, collect, &stats);
			click("start");
			check(waitStatus(2), "media running");
			Sleep(550);
			click("stop");
			check(waitStatus(0), "media stopped");
			Sleep(400);
			obs_remove_raw_audio_callback(0, collect, &stats);
			blog(LOG_INFO, "ACT audio %s peak=%f nonzero=%u", file, stats.peak, stats.nonzero);
			float peak = std::string(file) == "media.bactgame" ? 6000.f / 32768 : 12000.f / 32768;
			check(std::abs(stats.peak - peak) < .0001f && stats.nonzero == 4600, file);
		}
	} else if (extra) {
		obs_sceneitem_set_visible(original, false);
		Sleep(400);
		extended(input);
	} else {
		measure("stopped");
		graphics([&] {
			check(!game->captures && !game->reduced, "stopped");
			setInput(source);
			check(!game->input, "self");
			setInput(root);
			check(!game->input, "cycle");
			fixture->moving = false;
			fixture->x = 211;
			setInput(input);
			check(OBSGetStrongRef(game->input) == input, "bound");
		});
		obs_sceneitem_set_visible(original, false);
		Sleep(500);
		graphics([&] {
			snapshot("still");
			check(game->input && game->visible, "original hidden");
			fixture->moving = true;
			game->present = record;
		});
		measure("active");
		graphics([&] {
			game->present = nullptr;
			check(game->captures > 0 && game->visible, "active results");
			snapshot("moving");
			fixture->moving = false;
			fixture->w = 540;
			fixture->h = 960;
			fixture->x = 125;
		});
		Sleep(450);
		graphics([&] { snapshot("portrait"); });
		auto opts = obs_data_create();
		auto file = (dir / "icon.png").u8string();
		obs_data_set_string(opts, "file", file.c_str());
		auto image = obs_source_create("image_source", "Icon", opts, nullptr);
		obs_data_release(opts);
		if (image) {
			graphics([&] { setInput(image); });
			Sleep(600);
			graphics([&] { snapshot("icon"); });
			obs_source_remove(image);
			Sleep(300);
			graphics([&] { check(!game->input && !game->visible && !game->reduced, "removed"); });
			obs_source_release(image);
		} else
			check(false, "image source");
		graphics([&] {
			fixture->w = 1280;
			fixture->h = 720;
			fixture->x = 211;
			setInput(input);
		});
		Sleep(300);
		obs_sceneitem_set_visible(item, false);
		Sleep(300);
		unsigned whenHidden = 0;
		graphics([&] { whenHidden = game->captures; });
		Sleep(300);
		graphics([&] {
			check(game->captures == whenHidden && !game->reduced && !game->visible, "game hidden");
		});
		obs_sceneitem_set_visible(item, true);
		Sleep(350);
		graphics([&] { check(game->captures > whenHidden, "resume"); });
		obs_set_output_source(1, nullptr);
		Sleep(300);
		graphics([&] { check(!game->visible && !game->reduced, "scene off"); });
		obs_set_output_source(1, root);
		Sleep(300);
		auto second = obs_scene_add(scene, source);
		Sleep(250);
		graphics([&] { check(game->repeats > 0, "repeated presentation"); });
		obs_sceneitem_remove(second);
		if (GetEnvironmentVariableW(L"ACT_IPC", nullptr, 0)) {
			Channel ch;
			if (ch.start((dir / "mask-worker.exe").wstring())) {
				graphics([&] {
					game->channel = &ch;
					fixture->moving = true;
					game->present = record;
				});
				measure("worker");
				graphics([&] {
					check(!samples.empty() && !game->invalid && game->visible, "worker matched");
					if (game->visible)
						snapshot("worker");
					game->present = nullptr;
					game->channel = nullptr;
				});
			} else
				blog(LOG_ERROR, "ACT FAIL AppContainer %lu", ch.failure ? ch.failure : GetLastError());
		}
	}
	trace << "cleanup" << std::endl;
	graphics([&] {
		if (input)
			setInput(input, false);
		check(!game->input && !game->visible && !game->reduced, "stop");
	});
	obs_set_output_source(1, nullptr);
	graphics([] { game = nullptr; });
	obs_source_remove(root);
	obs_scene_release(scene);
	obs_source_release(source);
	obs_source_release(input);
	blog(LOG_INFO, "ACT complete");
	trace << "complete" << std::endl;
	const bool posted = PostMessageW(hwnd, WM_CLOSE, 0, 0) != 0;
	trace << "close " << posted << std::endl;
}
} // namespace
void installProbe()
{
	wchar_t path[MAX_PATH]{};
	if (!GetEnvironmentVariableW(L"ACT_PROBE_DIR", path, MAX_PATH))
		return;
	dir = path;
	obs_source_info i{};
	i.id = "act_fixture";
	i.type = OBS_SOURCE_TYPE_INPUT;
	i.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_CUSTOM_DRAW;
	i.get_name = [](void *) {
		return "Mask probe";
	};
	i.get_width = [](void *f) {
		return static_cast<Fixture *>(f)->w;
	};
	i.get_height = [](void *f) {
		return static_cast<Fixture *>(f)->h;
	};
	i.create = [](obs_data_t *, obs_source_t *) -> void * {
		fixture = new Fixture;
		return fixture;
	};
	i.destroy = [](void *f) {
		delete static_cast<Fixture *>(f);
	};
	i.video_render = [](void *f, gs_effect_t *) {
		auto a = static_cast<Fixture *>(f);
		if (sweeping && game && game->channel) {
			++a->renders;
			sweep.render(*game->channel);
			return;
		}
		// Advance only the age of an unsent frame. The OBS video thread never sleeps.
		if (a->ageNextInput && game && game->previous && game->previous->update && !game->pending) {
			auto &prev = *game->previous;
			prev.captured -= prev.budget + 1;
			a->agedFrame = prev.frame;
			a->ageNextInput = false;
		}
		if (a->moving)
			a->x = 5 + 8 * unsigned((game && game->input ? game->tick : a->renders) % 115);
		a->render();
	};
	obs_register_source(&i);
	obs_source_info a{};
	a.id = "act_tone";
	a.type = OBS_SOURCE_TYPE_INPUT;
	a.output_flags = OBS_SOURCE_AUDIO;
	a.get_name = [](void *) { return "Probe tone"; };
	a.create = [](obs_data_t *, obs_source_t *s) -> void * { return s; };
	a.destroy = [](void *) {};
	obs_register_source(&a);
	samples.reserve(512);
	obs_frontend_add_event_callback(
		[](obs_frontend_event ev, void *) {
			if (ev == OBS_FRONTEND_EVENT_FINISHED_LOADING)
				test = std::thread(run);
		},
		nullptr);
}
} // namespace act
void obs_module_unload(void)
{
	if (act::test.joinable())
		act::test.join();
}
