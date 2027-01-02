// Connects the parts with the game, see plugin.hpp.

#include "plugin.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <utility>

#include "demo.hpp"
#include "filter.hpp"
#include "input.hpp"
#include "pages.hpp"
#include "pick.hpp"
#include "presets.hpp"
#include "show.hpp"
#include "smooth.hpp"
#include "track.hpp"

namespace hli
{
	const bxt_api* api = nullptr;
	bxt_plugin* plugin = nullptr;
	Cvars cvars = {};

	bool On(bxt_cvar* cvar)
	{
		return api->cvar_float(plugin, cvar) != 0;
	}

	float Number(bxt_cvar* cvar, float min, float max)
	{
		const float number = api->cvar_float(plugin, cvar);
		return number >= min ? std::min(number, max) : min; // Also if it isn't a number.
	}

	std::string Text(bxt_cvar* cvar)
	{
		std::string text(256, '\0');
		size_t length;
		while ((length = api->cvar_string(plugin, cvar, &text[0], text.size())) >= text.size())
			text.resize(length + 1);
		text.resize(length);
		return text;
	}

	void Set(bxt_cvar* cvar, const std::string& value)
	{
		if (Text(cvar) != value)
			api->cvar_set(plugin, cvar, value.c_str());
	}

	void Print(const std::string& text)
	{
		api->print(plugin, (text + '\n').c_str());
	}

	std::string Short(float number)
	{
		char text[32];
		std::snprintf(text, sizeof(text), "%g", number);
		return text;
	}

	std::string Lower(std::string text)
	{
		for (auto& letter : text)
			letter = static_cast<char>(std::tolower(static_cast<unsigned char>(letter)));
		return text;
	}

	cl_enginefunc_t* Client()
	{
		return static_cast<cl_enginefunc_t*>(api->get_interface(plugin, "cl_enginefuncs"));
	}

	bool InDemo()
	{
		const auto client = Client();
		return client && client->pDemoAPI && client->pDemoAPI->IsPlayingback();
	}

	bool Recording()
	{
		const auto client = Client();
		return client && client->pDemoAPI && client->pDemoAPI->IsRecording();
	}

	float GameTime()
	{
		const auto client = Client();
		return client ? client->GetClientTime() : 0;
	}

	std::string Map()
	{
		// It's a path like maps/c1a0.bsp.
		const auto client = Client();
		const auto level = client ? client->pfnGetLevelName() : nullptr;
		std::string name = level ? level : "";
		name.erase(0, name.find_last_of("/\\") + 1);
		return name.substr(0, name.rfind('.'));
	}

	double Now()
	{
		return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
	}

	bxt_menu_look Look()
	{
		bxt_menu_look look = {};
		api->menu_look(plugin, &look, sizeof(look));
		return look;
	}

	bool Hidden()
	{
		return api->hud_hidden(plugin);
	}

	bool KeysOff()
	{
		return api->keys_off(plugin);
	}

	namespace
	{
		bool AddCvars()
		{
			const struct { bxt_cvar*& cvar; const char* name; const char* value; } ALL[] = {
				{ cvars.hide, "hli_hide", "0" },
				{ cvars.track_all, "hli_npc_track_all", "0" },
				{ cvars.types, "hli_npc_track_types", "" },
				{ cvars.text, "hli_npc_text", "1" },
				{ cvars.excluded, "hli_npc_track_excluded", filter::DEFAULTS },
				{ cvars.dead, "hli_npc_dead", "1" },
				{ cvars.spawnflags, "hli_npc_spawnflags", "0" },
				{ cvars.squads, "hli_squads", "0" },
				{ cvars.nodes, "hli_nodes", "0" },
				{ cvars.node_links, "hli_node_links", "1" },
				{ cvars.cine, "hli_cine", "0" },
				{ cvars.cine_possess, "hli_cine_possess", "1" },
				// These don't have a variable in the original, where they are always on.
				{ cvars.routes, "hli_routes", "0" },
				{ cvars.bbox, "hli_bbox", "0" },
				{ cvars.sounds, "hli_sounds", "0" },
				{ cvars.sound_range, "hli_sound_range", "0" },
				{ cvars.sound_links, "hli_sound_links", "0" },
				{ cvars.bigmomma, "hli_bigmomma", "0" },
				{ cvars.demo, "hli_demo", "1" },
				{ cvars.preset_auto, "hli_preset_auto", "1" },
				{ cvars.menu_position, "hli_menu_position", "" },
				{ cvars.menu_size, "hli_menu_size", "" },
				{ cvars.menu_keys, "hli_menu_keys", "" },
				{ cvars.menu_keep_pointer, "hli_menu_keep_pointer", "1" },
			};
			for (const auto& one : ALL) {
				one.cvar = api->cvar(plugin, one.name, one.value);
				if (!one.cvar) {
					Print(std::string("hlinspect can't add the variable ") + one.name + ", because something else has this name.");
					return false;
				}
			}
			return true;
		}

		// The labels right after the HUD are the ones of the screen. The camera plugin asks for more, for each of its views.
		bool screen_labels = false;

		void Labels()
		{
			show::Labels();
			if (input::PointerOut())
				pick::FindInView();
			if (std::exchange(screen_labels, false))
				input::DrawOverlay();
		}

		void Handle(bxt_event event, const char* text)
		{
			switch (event) {
			case BXT_EVENT_FRAME:
				input::Frame();
				break;
			case BXT_EVENT_HUD:
				// Only once in a frame, also with several views.
				if (!InDemo()) {
					track::Update();
					presets::Update();
					demo::Record();
				}
				show::Hud();
				screen_labels = true;
				break;
			case BXT_EVENT_KEY:
				input::Key(text);
				break;
			case BXT_EVENT_MOUSE_LOST:
				input::PointerLost();
				break;
			case BXT_EVENT_LABELS:
				Labels();
				break;
			case BXT_EVENT_WORLD:
				if (input::PointerOut())
					pick::KeepEyes();
				show::World();
				break;
			case BXT_EVENT_MAP:
				presets::Learn();
				game::NewLevel();
				smooth::Forget();
				track::Loaded();
				pages::Forget();
				break;
			case BXT_EVENT_DEMO_RECORD:
				demo::OnRecord();
				break;
			case BXT_EVENT_DEMO_PLAY:
				demo::OnPlay();
				smooth::Forget();
				pages::Forget();
				break;
			case BXT_EVENT_DEMO_STOP:
				demo::OnStop();
				smooth::Forget();
				pages::Forget();
				break;
			case BXT_EVENT_DEMO_DATA: {
				size_t size = 0;
				const auto data = api->demo_read(plugin, &size);
				demo::OnData(data, size);
				break;
			}
			case BXT_EVENT_UNLOAD:
				presets::Learn();
				input::StopHooks();
				break;
			default:
				break;
			}
		}

		void BXT_CALL OnEvent(bxt_plugin*, const char* text, void* event)
		{
			Handle(static_cast<bxt_event>(reinterpret_cast<std::intptr_t>(event)), text);
		}
	}
}

using namespace hli;

BXT_PLUGIN_EXPORT int BXT_CALL bxt_plugin_main(const bxt_api* bxt, bxt_plugin* self)
{
	api = bxt;
	plugin = self;
	if (api->version < 11) {
		Print("hlinspect needs a newer version of Bunnymod XT, with plugin API 11.");
		return 0;
	}
	if (!AddCvars() || !AddCommands() || !input::Hook())
		return 0;

	presets::Read();
	for (const auto event : { BXT_EVENT_FRAME, BXT_EVENT_HUD, BXT_EVENT_WORLD, BXT_EVENT_MAP, BXT_EVENT_DEMO_RECORD, BXT_EVENT_DEMO_PLAY,
			BXT_EVENT_DEMO_STOP, BXT_EVENT_DEMO_DATA, BXT_EVENT_UNLOAD, BXT_EVENT_LABELS, BXT_EVENT_KEY, BXT_EVENT_MOUSE_LOST })
		api->on(plugin, event, OnEvent, reinterpret_cast<void*>(static_cast<std::intptr_t>(event)));
	return 1;
}
