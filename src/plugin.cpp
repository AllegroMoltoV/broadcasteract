// SPDX-License-Identifier: GPL-2.0-or-later
#define NOMINMAX
#include "game.hpp"
OBS_DECLARE_MODULE()
OBS_MODULE_USE_DEFAULT_LOCALE("broadcasteract", "en-US")
#define TR(key) obs_module_text(key)
template<act::Game::Command C> static bool button(obs_properties_t *, obs_property_t *, void *data)
{
	if (data)
		static_cast<act::Game *>(data)->command = C;
	return false;
}
template<act::Game::Command C> static void keypress(void *data, obs_hotkey_id, obs_hotkey_t *, bool pressed)
{
	if (pressed)
		static_cast<act::Game *>(data)->command = C;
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
		g->assign(s);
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
		obs_properties_add_button2(p, "start", TR("Start"), button<Game::Command::Start>, data);
		obs_properties_add_button2(p, "stop", TR("Stop"), button<Game::Command::Stop>, data);
		obs_properties_add_button2(p, "reload", TR("Reload"), button<Game::Command::Reload>, data);
		return p;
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
		return static_cast<Game *>(data)->sound.mix(ts, out, channels, rate);
	};
	obs_register_source(&i);
#ifdef ACT_PROBE
	installProbe();
#endif
	return true;
}
