// SPDX-License-Identifier: GPL-2.0-or-later
#define NOMINMAX
#include "game.hpp"
OBS_DECLARE_MODULE()
OBS_MODULE_USE_DEFAULT_LOCALE("broadcasteract", "en-US")
#define TR(key) obs_module_text(key)
template<act::Game::Command C> static void keypress(void *data, obs_hotkey_id, obs_hotkey_t *, bool pressed)
{
	if (pressed)
		static_cast<act::Game *>(data)->request(C==act::Game::Command::Start?"start":"stop");
}
namespace act {
struct Choices {
	obs_property_t *list;
	obs_source_t *owner;
	bool audio = false;
};
static bool listInput(void *data, obs_source_t *s)
{
	auto choices = static_cast<Choices *>(data);
	auto list = choices->list;
	if (choices->audio ? validAudio(choices->owner, s) : validInput(choices->owner, s))
		obs_property_list_add_string(list, obs_source_get_name(s), obs_source_get_uuid(s));
	return true;
}
#ifdef ACT_PROBE
void installProbe();
#endif
} // namespace act
using namespace act;
bool obs_module_load(void)
{
	obs_source_info i{};
	i.id = "broadcasteract";
	i.type = OBS_SOURCE_TYPE_INPUT;
	i.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_CUSTOM_DRAW | OBS_SOURCE_AUDIO;
	i.get_name = [](void *) {
		return "Broadcasteract";
	};
	i.get_width = [](void *p) {
		return static_cast<Game *>(p)->canvasW.load();
	};
	i.get_height = [](void *p) {
		return static_cast<Game *>(p)->canvasH.load();
	};
	i.create = [](obs_data_t *s, obs_source_t *source) -> void * {
		auto g = new Game(source);
		auto percent = [s](const char *key) {
			auto v = obs_data_has_user_value(s, key) ? obs_data_get_int(s, key) : 100;
			return v >= 0 && v <= 100 ? int(v) : 100;
		};
		g->dock->bgmPercent = percent("bgmPercent");
		g->dock->sePercent = percent("sePercent");
		g->assign(s);
		proc_handler_add(obs_source_get_proc_handler(source),"void broadcasteract_command(string action, out bool accepted)",
			[](void *data,calldata_t *params) {
				auto game=static_cast<Game *>(data);
				calldata_set_bool(params,"accepted",game->request(calldata_string(params,"action")));
			},g);
		obs_hotkey_register_source(source, "broadcasteract.start", TR("Start"), keypress<Game::Command::Start>,
					   g);
		obs_hotkey_register_source(source, "broadcasteract.stop", TR("Stop"), keypress<Game::Command::Stop>, g);
		return g;
	};
	i.destroy = [](void *g) {
		delete static_cast<Game *>(g);
	};
	i.get_properties = [](void *data) {
		auto p = obs_properties_create();
		obs_properties_add_path(p, "package", TR("Package"), OBS_PATH_FILE, "Broadcasteract (*.bactgame)", nullptr);
		std::string id, audioId;
		bool manual = false;
		const char *state = "Stopped";
		if (data) {
			auto g = static_cast<Game *>(data);
			std::lock_guard guard(g->infoLock);
			id = g->inputId;
			audioId = g->audioId;
			manual = g->manual;
			const char *labels[] = {"Stopped", "Ready",   "Playing", "RuntimeError",
						"Missing", "Loading", "Choose", "WrongExtension"};
			state = g->unsupported ? "Unsupported" : g->loadError ? "LoadError" : labels[g->status.load()];
		}
		obs_properties_add_text(p, "status", TR(state), OBS_TEXT_INFO);
		auto label = std::string(TR("Input")) + " " + id;
		auto list = obs_properties_add_list(p, "input", label.c_str(), OBS_COMBO_TYPE_LIST,
						    OBS_COMBO_FORMAT_STRING);
		obs_property_list_add_string(list, TR("Unassigned"), "");
		obs_property_set_visible(list, !id.empty());
		if (!id.empty()) {
			Choices choices{list, static_cast<Game *>(data)->owner};
			obs_enum_sources(listInput, &choices);
			obs_enum_scenes(listInput, &choices);
			obs_properties_add_text(p, "standby", manual ? TR("ManualStandby") : TR("Standby"), OBS_TEXT_INFO);
		}
		if (!audioId.empty()) {
			auto name = std::string(TR("AudioInput")) + " " + audioId;
			auto choices = obs_properties_add_list(p, "audioInput", name.c_str(), OBS_COMBO_TYPE_LIST,
							       OBS_COMBO_FORMAT_STRING);
			obs_property_list_add_string(choices, TR("Unassigned"), "");
			Choices sources{choices, static_cast<Game *>(data)->owner, true};
			obs_enum_sources(listInput, &sources);
		}
		return p;
	};
	// OBS saves each registration separately. Avoid an update that would restart the game.
	i.save = [](void *data, obs_data_t *s) {
		auto &port = *static_cast<Game *>(data)->dock;
		auto save = [s](const char *key, int value) {
			if (value != 100 || obs_data_has_user_value(s, key))
				obs_data_set_int(s, key, value);
		};
		save("bgmPercent", port.bgmPercent.load());
		save("sePercent", port.sePercent.load());
	};
	i.update = [](void *g, obs_data_t *s) {
		static_cast<Game *>(g)->assign(s);
	};
	i.enum_active_sources = [](void *p, obs_source_enum_proc_t cb, void *param) {
		auto g = static_cast<Game *>(p);
		std::lock_guard guard(g->lock);
		if (g->input) {
			auto source = OBSGetStrongRef(g->input);
			if (source)
				cb(g->owner, source, param);
		}
	};
	i.video_tick = [](void *g, float) {
		static_cast<Game *>(g)->step();
	};
	i.video_render = [](void *g, gs_effect_t *) {
		static_cast<Game *>(g)->render();
	};
	i.audio_mix = [](void *data, uint64_t *ts, audio_output_data *out, size_t channels, size_t rate) {
		auto g = static_cast<Game *>(data);
		return g->sound.mix(ts, out, channels, rate,
		                    g->dock->bgmPercent.load() / 100.f, g->dock->sePercent.load() / 100.f);
	};
	obs_register_source(&i);
	installDock();
#ifdef ACT_PROBE
	installProbe();
#endif
	return true;
}
