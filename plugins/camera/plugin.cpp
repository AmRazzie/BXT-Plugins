// A camera in the level, with its view in a corner of the screen.

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <memory>
#include <string>

#include "game.hpp"

using namespace camera;

namespace
{
	constexpr int MARGIN = 10;

	const bxt_api* api;
	bxt_plugin* plugin;
	std::unique_ptr<BxtGame> game;
	std::unique_ptr<Camera> view;

	struct
	{
		bxt_cvar* show;
		bxt_cvar* size;
		bxt_cvar* position;
		bxt_cvar* fov;
		bxt_cvar* player;
		bxt_cvar* far_entities;
		bxt_cvar* far_effects;
	} cvars;

	struct Placed
	{
		Vec3 origin, angles;
	};
	// One for each map, so the camera is still there after loading a save or coming back to the map.
	std::map<std::string, Placed> cameras;

	// The player's view in the last frame.
	Placed player_view;
	// The engine's variable, if the parameters of V_CalcRefdef() are one and not on the stack.
	ref_params_t* engine_params;
	bool told_missing = false;

	void Print(const std::string& text)
	{
		api->print(plugin, (text + '\n').c_str());
	}

	// The names of the functions below are the ones in Bunnymod XT. These are what they call next.
	void (__cdecl* next_V_CalcRefdef)(ref_params_t*);
	int (__cdecl* next_CL_IsThirdPerson)();
	void (__cdecl* next_HUD_Init)();
	void (__cdecl* next_HUD_VidInit)();
	void (__cdecl* next_HUD_Redraw)(float, int);
	void (__cdecl* next_HUD_Frame)(double);
	void (__cdecl* next_HUD_DrawTransparentTriangles)();
	int (__cdecl* next_HUD_AddEntity)(int, cl_entity_t*, char*);
	int (__cdecl* next_V_FadeAlpha)();
	void (__cdecl* next_R_DrawViewModel)();
	void (__cdecl* next_R_PreDrawViewModel)();
	void (__cdecl* next_R_DrawParticles)();
	void (__cdecl* next_R_SetFrustum)();
	int (__cdecl* next_AddToFullPack)(entity_state_t*, int, edict_t*, edict_t*, int, int, unsigned char*);

	bool HasFunction(const char* name)
	{
		return api->game_function(plugin, name) != nullptr;
	}

	void CallGame(const char* name)
	{
		if (const auto function = reinterpret_cast<void (__cdecl*)()>(api->game_function(plugin, name)))
			function();
	}

	bool ThirdPerson()
	{
		return next_CL_IsThirdPerson && HasFunction("client:CL_IsThirdPerson") && next_CL_IsThirdPerson();
	}

	int __cdecl CL_IsThirdPerson()
	{
		return next_CL_IsThirdPerson();
	}

	void FindEngineParams(ref_params_t* params)
	{
		size_t size = 0;
		const auto base = reinterpret_cast<uintptr_t>(api->module(plugin, "engine", &size));
		const auto address = reinterpret_cast<uintptr_t>(params);
		engine_params = base && address >= base && address < base + size ? params : nullptr;
	}

	void __cdecl V_CalcRefdef(ref_params_t* params)
	{
		if (view->BeginView(*params, ThirdPerson()))
			return;

		next_V_CalcRefdef(params);
		player_view = {
			{ params->vieworg[0], params->vieworg[1], params->vieworg[2] },
			{ params->viewangles[0], params->viewangles[1], params->viewangles[2] },
		};

		if (!engine_params)
			FindEngineParams(params);
		// Asks the engine for the view of the camera after this one.
		view->EndPlayerView(*params);
	}

	void __cdecl HUD_VidInit()
	{
		view->ForgetEntities();
		next_HUD_VidInit();
	}

	void __cdecl HUD_Redraw(float time, int intermission)
	{
		// All views are drawn.
		view->EndFrame();
		next_HUD_Redraw(time, intermission);
	}

	void __cdecl HUD_Frame(double time)
	{
		// Also if there was no HUD.
		view->EndFrame();
		next_HUD_Frame(time);
	}

	void __cdecl HUD_DrawTransparentTriangles()
	{
		if (view->DrawingPlayer()) {
			next_HUD_DrawTransparentTriangles();
			return;
		}
		// Without what Bunnymod XT and other plugins draw.
		if (view->DrawingCamera())
			CallGame("client:HUD_DrawTransparentTriangles");
		view->EndTriangles();
	}

	// Entities that are only there for the camera stay out of the player's view.
	int __cdecl HUD_AddEntity(int type, cl_entity_t* entity, char* model_name)
	{
		const int added = next_HUD_AddEntity(type, entity, model_name);
		if (!view->IsOnlyForCamera(type, entity))
			return added;
		if (added)
			view->KeepForCamera(type, entity);
		return 0;
	}

	int __cdecl V_FadeAlpha()
	{
		return view->SkipFade() ? 0 : next_V_FadeAlpha();
	}

	void __cdecl R_DrawViewModel()
	{
		if (view->DrawingPlayer())
			next_R_DrawViewModel();
	}

	void __cdecl R_PreDrawViewModel()
	{
		if (view->DrawingPlayer())
			next_R_PreDrawViewModel();
	}

	void __cdecl R_DrawParticles()
	{
		if (view->DrawingPlayer() || view->DrawingCamera())
			next_R_DrawParticles();
	}

	void __cdecl R_SetFrustum()
	{
		if (view->DrawingPlayer()) {
			next_R_SetFrustum();
			return;
		}
		if (const auto fov = static_cast<float*>(api->get_interface(plugin, "engine:scr_fov_value")))
			view->SetFov(*fov);
		// Bunnymod XT would use the field of view from its own settings.
		CallGame("engine:R_SetFrustum");
	}

	int __cdecl AddToFullPack(entity_state_t* state, int index, edict_t* entity, edict_t* host, int host_flags,
		int is_player, unsigned char* set)
	{
		int added = next_AddToFullPack(state, index, entity, host, host_flags, is_player, set);
		if (host != game->PlayerEdict())
			return added;
		if (const auto camera_set = view->CheckEntity(index, added != 0, set)) {
			added = next_AddToFullPack(state, index, entity, host, host_flags, is_player, camera_set);
			if (added)
				view->AddedEntity(index);
		}
		return added;
	}

	// Bunnymod XT doesn't hook this function, so it's hooked here.
	namespace effects
	{
		using AddEntity = int (*)(cl_entity_t*);
		using PlaySound = void (*)(TEMPENTITY*, float);
		using Update = void (__cdecl*)(double, double, double, TEMPENTITY**, TEMPENTITY**, AddEntity, PlaySound);

		void* target;
		void* original;
		AddEntity engine_add_entity;
		bool tried = false;

		// The game removes effects when the engine doesn't accept them for the player's view.
		int AddOrKeep(cl_entity_t* entity)
		{
			const int added = engine_add_entity(entity);
			return added ? added : view->KeepEffect(entity);
		}

		void __cdecl HUD_TempEntUpdate(double frame_time, double client_time, double gravity, TEMPENTITY** free_list,
			TEMPENTITY** active_list, AddEntity add_entity, PlaySound play_sound)
		{
			if (view->WantsEffects()) {
				engine_add_entity = add_entity;
				add_entity = AddOrKeep;
			}
			reinterpret_cast<Update>(original)(frame_time, client_time, gravity, free_list, active_list, add_entity, play_sound);
		}

		void Hook()
		{
			if (tried)
				return;
			tried = true;
			target = api->symbol(plugin, "client", "HUD_TempEntUpdate");
			if (target && !api->hook(plugin, target, reinterpret_cast<void*>(HUD_TempEntUpdate), &original))
				target = nullptr;
		}

		// The game can load its client library again.
		void Reset()
		{
			if (target)
				api->unhook(plugin, target);
			target = nullptr;
			tried = false;
		}
	}

	void __cdecl HUD_Init()
	{
		effects::Reset();
		effects::Hook();
		next_HUD_Init();
	}

	struct Function
	{
		const char* name;
		void* detour;
		void** next;
		const char* without; // What doesn't work without it.
	};

#define FUNCTION(module, name, without) \
	{ module ":" #name, reinterpret_cast<void*>(name), reinterpret_cast<void**>(&next_##name), without }

	const Function functions[] = {
		FUNCTION("client", V_CalcRefdef, "there is no picture"),
		FUNCTION("client", CL_IsThirdPerson, nullptr),
		FUNCTION("client", HUD_Init, nullptr),
		FUNCTION("client", HUD_VidInit, nullptr),
		FUNCTION("client", HUD_Redraw, "there is no picture"),
		FUNCTION("client", HUD_Frame, nullptr),
		FUNCTION("client", HUD_DrawTransparentTriangles, "the picture also has what other plugins draw"),
		FUNCTION("client", HUD_AddEntity, "you can see far entities through the sky"),
		FUNCTION("engine", V_FadeAlpha, "the picture has the screen fade"),
		FUNCTION("engine", R_DrawViewModel, "the picture can have your weapon"),
		FUNCTION("engine", R_PreDrawViewModel, nullptr),
		FUNCTION("engine", R_DrawParticles, nullptr),
		FUNCTION("engine", R_SetFrustum, "bxt_camera_fov doesn't work"),
		FUNCTION("server", AddToFullPack, "there are no far entities"),
	};

#undef FUNCTION

	void TellMissing()
	{
		if (told_missing)
			return;
		told_missing = true;
		for (const auto& function : functions)
			if (function.without && !HasFunction(function.name))
				Print(std::string(function.name) + " wasn't found in this game, so " + function.without + ".");
		if (!api->get_interface(plugin, "engine:scr_fov_value"))
			Print("scr_fov_value wasn't found in this game, so bxt_camera_fov doesn't work.");
		if (!effects::target)
			Print("HUD_TempEntUpdate couldn't be hooked in this game, so there are no far effects.");
	}

	std::string Map()
	{
		const auto client = game->Client();
		const auto level = client ? client->pfnGetLevelName() : nullptr;
		std::string name = level ? level : "";
		if (name.compare(0, 5, "maps/") == 0)
			name.erase(0, 5);
		if (name.size() > 4 && name.compare(name.size() - 4, 4, ".bsp") == 0)
			name.resize(name.size() - 4);
		return name;
	}

	bool Enabled(bxt_cvar* cvar)
	{
		return api->cvar_float(plugin, cvar) != 0;
	}

	// Also replaces values that aren't numbers.
	float Number(bxt_cvar* cvar, float min, float max)
	{
		const float value = api->cvar_float(plugin, cvar);
		return value != value ? min : std::min(std::max(value, min), max);
	}

	void Place(const Placed& placed)
	{
		const auto map = Map();
		if (map.empty()) {
			Print("Load a map first.");
			return;
		}
		cameras[map] = placed;

		char text[256];
		std::snprintf(text, sizeof(text), "Placed the camera. To put it here again: bxt_camera_set %.2f %.2f %.2f %.2f %.2f",
			placed.origin.x, placed.origin.y, placed.origin.z, placed.angles.x, placed.angles.y);
		Print(text);
		if (!Enabled(cvars.show))
			Print("Its view is hidden, bxt_camera 1 shows it.");
		TellMissing();
	}

	void BXT_CALL PlaceCommand(bxt_plugin*, int, const char* const*, void*)
	{
		auto placed = player_view;
		placed.angles.z = 0;
		Place(placed);
	}

	void BXT_CALL SetCommand(bxt_plugin*, int argc, const char* const* argv, void*)
	{
		float values[5];
		bool valid = argc == 6;
		for (int i = 0; i < 5 && valid; ++i) {
			char* end;
			values[i] = std::strtof(argv[i + 1], &end);
			valid = end != argv[i + 1] && !*end && std::abs(values[i]) <= 100000;
		}
		if (!valid) {
			Print("Usage: bxt_camera_set <x> <y> <z> <pitch> <yaw>");
			return;
		}
		Place({ { values[0], values[1], values[2] }, { values[3], values[4], 0 } });
	}

	void BXT_CALL RemoveCommand(bxt_plugin*, int, const char* const*, void*)
	{
		cameras.erase(Map());
	}

	void BXT_CALL Hud(bxt_plugin*, const char*, void*)
	{
		const auto placed = Enabled(cvars.show) ? cameras.find(Map()) : cameras.end();
		if (placed == cameras.end()) {
			view->Set(nullptr);
			return;
		}

		bxt_screen screen;
		api->screen(plugin, &screen);
		CameraView settings;
		settings.origin = placed->second.origin;
		settings.angles = placed->second.angles;

		const float scale = Number(cvars.size, 0.05f, 1);
		settings.width = static_cast<int>(screen.width * scale);
		settings.height = static_cast<int>(screen.height * scale);
		// A big picture has no room for the margin.
		settings.x = std::min(MARGIN, screen.width - settings.width);
		settings.y = std::min(MARGIN, screen.height - settings.height);
		char text[32];
		api->cvar_string(plugin, cvars.position, text, sizeof(text));
		std::string corner(text);
		for (auto& letter : corner)
			letter = static_cast<char>(std::tolower(static_cast<unsigned char>(letter)));
		if (corner.find("right") != std::string::npos)
			settings.x = screen.width - settings.width - settings.x;
		if (corner.find("bottom") != std::string::npos)
			settings.y = screen.height - settings.height - settings.y;

		settings.fov = Number(cvars.fov, 10, 150);
		settings.player = Enabled(cvars.player);
		settings.far_entities = Enabled(cvars.far_entities);
		settings.far_effects = Enabled(cvars.far_effects);
		view->Set(&settings);
	}

	void BXT_CALL Frame(bxt_plugin*, const char*, void*)
	{
		// For when the plugin is loaded in the middle of the game.
		effects::Hook();
	}

	void BXT_CALL Unload(bxt_plugin*, const char*, void*)
	{
		view->Set(nullptr);
		view->EndFrame();
		// The engine can keep this from the last view, and then it wouldn't draw the player's view anymore.
		if (engine_params)
			engine_params->onlyClientDraw = 0;
	}
}

BXT_PLUGIN_EXPORT int BXT_CALL bxt_plugin_main(const bxt_api* bxt, bxt_plugin* self)
{
	api = bxt;
	plugin = self;
	if (api->version < 3) {
		Print("The camera needs a newer version of Bunnymod XT, with plugin API 3.");
		return 0;
	}

	game = std::make_unique<BxtGame>(api, plugin);
	view = std::make_unique<Camera>(*game);

	const auto cvar = [](bxt_cvar*& out, const char* name, const char* value) {
		out = api->cvar(plugin, name, value);
		return out != nullptr;
	};
	if (!cvar(cvars.show, "bxt_camera", "1")
		|| !cvar(cvars.size, "bxt_camera_size", "0.3")
		|| !cvar(cvars.position, "bxt_camera_position", "topleft")
		|| !cvar(cvars.fov, "bxt_camera_fov", "90")
		|| !cvar(cvars.player, "bxt_camera_player", "1")
		|| !cvar(cvars.far_entities, "bxt_camera_far_entities", "1")
		|| !cvar(cvars.far_effects, "bxt_camera_far_effects", "1")
		|| !api->command(plugin, "bxt_camera_place", PlaceCommand, nullptr)
		|| !api->command(plugin, "bxt_camera_set", SetCommand, nullptr)
		|| !api->command(plugin, "bxt_camera_remove", RemoveCommand, nullptr))
		return 0;

	for (const auto& function : functions)
		if (!api->hook_bxt(plugin, function.name, function.detour, function.next)) {
			Print(std::string("This version of Bunnymod XT doesn't have ") + function.name + ", which the camera needs.");
			return 0;
		}

	api->on(plugin, BXT_EVENT_HUD, Hud, nullptr);
	api->on(plugin, BXT_EVENT_FRAME, Frame, nullptr);
	api->on(plugin, BXT_EVENT_UNLOAD, Unload, nullptr);
	return 1;
}
