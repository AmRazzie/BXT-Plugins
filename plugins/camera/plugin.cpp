// A camera in the level, with its view in a corner of the screen.

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "demos.hpp"
#include "game.hpp"
#include "menu.hpp"
#include "mouse.hpp"
#include "playback.hpp"
#include "cameras.hpp"
#include "recording.hpp"
#include "saved.hpp"

#include "HLSDK/public/keydefs.h"

#ifndef _WIN32
#include <dlfcn.h>
#endif

using namespace camera;

namespace
{
	constexpr int MARGIN = 10;
	constexpr float MIN_FOV = 10, MAX_FOV = 150;
	constexpr float DEFAULT_SPEED = 320;
	constexpr float DEFAULT_DEMO_SECONDS = 5;
	constexpr int STOP = 1 << 5; // SND_STOP

	const bxt_api* api;
	bxt_plugin* plugin;
	std::unique_ptr<Recording> recording;
	std::unique_ptr<BxtGame> game;
	std::unique_ptr<Camera> view;
	std::unique_ptr<Mixer> mixer;
	std::unique_ptr<SavedCameras> saved;
	Playback playback;
	std::filesystem::path folder;
	bool whole_screen = false; // The camera's picture covers the player's view.

	struct
	{
		bxt_cvar* show;
		bxt_cvar* size;
		bxt_cvar* position;
		bxt_cvar* fov;
		bxt_cvar* fov_step;
		bxt_cvar* player;
		bxt_cvar* far_entities;
		bxt_cvar* far_effects;
		bxt_cvar* demo_everything;
		bxt_cvar* speed;
		bxt_cvar* select_time;
		bxt_cvar* follow_distance;
		bxt_cvar* follow_height;
		bxt_cvar* follow_smooth;
		bxt_cvar* follow_steady;
		bxt_cvar* follow_level;
		bxt_cvar* follow_wait;
		bxt_cvar* follow_stop;
		bxt_cvar* follow_stop_time;
		bxt_cvar* default_distance;
		bxt_cvar* default_height;
		bxt_cvar* default_smooth;
		bxt_cvar* default_steady;
		bxt_cvar* default_level;
		bxt_cvar* default_wait;
		bxt_cvar* default_stop;
		bxt_cvar* default_stop_time;
		bxt_cvar* menu_speed;
		bxt_cvar* menu_keys;
		bxt_cvar* menu_position;
		bxt_cvar* record_fps;
		bxt_cvar* record_bitrate;
		bxt_cvar* record_sound;
		bxt_cvar* record_encoder;
		bxt_cvar* record_codec;
		bxt_cvar* record_quality;
		bxt_cvar* record_height;
	} cvars;

	// Every camera has its own of these. The first variable is for the selected camera, and the second one for new cameras.
	const struct
	{
		const char* name; // In the file.
		bxt_cvar*& cvar;
		bxt_cvar*& standard;
		float FollowSettings::*value;
		float min, max;
	} follow_settings[] = {
		{ "distance", cvars.follow_distance, cvars.default_distance, &FollowSettings::distance, 0, 5000 },
		{ "height", cvars.follow_height, cvars.default_height, &FollowSettings::height, -5000, 5000 },
		{ "smooth", cvars.follow_smooth, cvars.default_smooth, &FollowSettings::smooth, 0, 10 },
		{ "steady", cvars.follow_steady, cvars.default_steady, &FollowSettings::steady, 0, 1 },
		{ "level", cvars.follow_level, cvars.default_level, &FollowSettings::level, 0, 1 },
		{ "wait", cvars.follow_wait, cvars.default_wait, &FollowSettings::wait, 0, 1 },
		{ "stop", cvars.follow_stop, cvars.default_stop, &FollowSettings::stop, 0, 2 },
		{ "stop_time", cvars.follow_stop_time, cvars.default_stop_time, &FollowSettings::stop_time, 0, 60 },
	};

	// For each map, so the cameras are still there after loading a save or coming back to the map.
	std::map<std::string, CameraList> cameras;

	// The player's view in the last frame.
	Place player_view;
	double view_seconds = 0; // How long the game went on since the camera was moved.
	Vec3 player_head; // The same, but it's also right in third person.
	float player_feet = 0;
	bool player_in_water = false;

	// Whether the player is on the ground. Depending on the engine, it's -1 or 0 in the air, and 0 can also be the entity that
	// the player stands on.
	struct
	{
		int value = 0, least = 1, most = 0;

		void Set(int new_value)
		{
			value = new_value;
			least = std::min(least, value);
			most = std::max(most, value);
		}

		// The value was always the same until now.
		bool Unknown() const { return least >= 0 && (least > 0 || most == 0); }
		bool OnGround() const { return least < 0 ? value >= 0 : value != 0; }
	} player_ground;
	// The engine's variable, if the parameters of V_CalcRefdef() are one and not on the stack.
	ref_params_t* engine_params;
	bool told_missing = false;

	namespace control
	{
		// The player's keys and mouse move the camera.
		bool enabled = false;
		void Demo();
		// Who turns the camera in demos.
		enum class Mouse { UNKNOWN, GAME, OWN };
		Mouse mouse = Mouse::UNKNOWN;
		// False while the player may use the console or the menu.
		bool in_game = false;
		// Whether the engine asks for the player's keys in demos, and if that turned the camera in this frame.
		bool engine_asks = false, turned_by_engine = false;
		std::map<int, std::string> held; // The keys and their commands.
	}

	// What the camera showed in the last frame, if it showed something.
	std::optional<Glide::View> shown;
	Follower follower;
	int follower_camera = 0; // The camera that it was used for.
	std::set<int> visible, last_visible; // The entities that the game gave to the engine in this frame and in the last one.
	Glide glide;
	double selected_at = -100; // For showing the name of the camera.
	constexpr double NAME_SECONDS = 2;
	constexpr float START_SECONDS = 0.5f; // For turning to a target that the camera waited for.

	void StopRecording();

	void CloseMenu();

	std::string* printed = nullptr; // For showing it in the menu, too.

	void Print(const std::string& text)
	{
		if (printed)
			*printed += (printed->empty() ? "" : "\n") + text;
		api->print(plugin, (text + '\n').c_str());
	}

	// The names of the functions below are the ones in Bunnymod XT. These are what they call next.
	void (__cdecl* next_V_CalcRefdef)(ref_params_t*);
	int (__cdecl* next_CL_IsThirdPerson)();
	void (__cdecl* next_HUD_Init)();
	void (__cdecl* next_HUD_Shutdown)();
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
	int (__cdecl* next_Host_FilterTime)(float);
	void (__cdecl* next_Cbuf_Execute)();
	void (__cdecl* next_Cbuf_AddText)(const char*);
	void (__cdecl* next_Key_Event)(int, int);
	int (__cdecl* next_HUD_Key_Event)(int, int, const char*);
	void (__cdecl* next_S_StartDynamicSound)(int, int, void*, float*, float, float, int, int);
	int (__cdecl* next_AddToFullPack)(entity_state_t*, int, edict_t*, edict_t*, int, int, unsigned char*);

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

	// The selected camera of this map, or nullptr.
	PlacedCamera* Selected()
	{
		const auto list = cameras.find(Map());
		return list == cameras.end() ? nullptr : list->second.Selected();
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

	double Now()
	{
		return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
	}

	// The voice of the suit is only in the player's ears.
	bool IsForPlayer(const char* name)
	{
		return !std::strncmp(name, "!HEV_", 5) || std::strstr(name, "fvox/");
	}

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

	void SetPlayerView(const ref_params_t& params)
	{
		player_view = {
			{ params.vieworg[0], params.vieworg[1], params.vieworg[2] },
			{ params.viewangles[0], params.viewangles[1], params.viewangles[2] },
		};
		player_head = player_view.origin;
		if (ThirdPerson())
			player_head = { params.simorg[0] + params.viewheight[0], params.simorg[1] + params.viewheight[1],
				params.simorg[2] + params.viewheight[2] };
		// The middle of the player is lower while ducking. The view is at exactly this height only then.
		const bool ducks = std::abs(params.viewheight[2] - 12) < 0.1f;
		player_feet = params.simorg[2] - (ducks ? 18 : 36);
		player_ground.Set(params.onground);
		player_in_water = params.waterlevel >= 2;
	}

	// Moves the selected camera right before it's drawn, when everything else is already where it should be.
	void MoveCamera();

	void FindEngineParams(ref_params_t* params)
	{
		size_t size = 0;
		const auto base = reinterpret_cast<uintptr_t>(api->module(plugin, "engine", &size));
		const auto address = reinterpret_cast<uintptr_t>(params);
		engine_params = base && address >= base && address < base + size ? params : nullptr;
	}

	// The code of a function in the engine. Bunnymod XT moves the first instructions somewhere else, with a jump to the rest.
	struct EngineCode
	{
		uintptr_t engine = 0;
		size_t engine_size = 0;
		uintptr_t rest = 0; // Where the function continues in the engine.
		std::vector<uint8_t> moved; // The instructions from the start that aren't there.

		explicit EngineCode(const char* name)
		{
			engine = reinterpret_cast<uintptr_t>(api->module(plugin, "engine", &engine_size));
			const auto function = reinterpret_cast<uintptr_t>(api->game_function(plugin, name));
			if (!engine || !function)
				return;
			rest = function;
			const auto start = Read(function, 32);
			for (size_t i = 5; i + 5 <= start.size(); ++i) {
				int32_t distance;
				std::memcpy(&distance, &start[i + 1], 4);
				const uintptr_t target = function + i + 5 + distance;
				if (start[i] == 0xE9 && Contains(target)) {
					moved.assign(start.begin(), start.begin() + i);
					rest = target;
					return;
				}
			}
		}

		bool Contains(uintptr_t address) const { return engine && address >= engine && address < engine + engine_size; }

		static std::vector<uint8_t> Read(uintptr_t address, size_t size)
		{
			std::vector<uint8_t> code;
			uint8_t bytes[16];
			for (size_t i = 0; i < size; i += sizeof(bytes)) {
				if (!api->read_memory(plugin, reinterpret_cast<void*>(address + i), bytes, sizeof(bytes)))
					break;
				code.insert(code.end(), bytes, bytes + sizeof(bytes));
			}
			return code;
		}
	};

	// For the first view of a frame in a demo, the engine calls V_CalcRefdef(), and then replaces everything in the parameters
	// with what's in the demo, also nextView. It looks at nextView again only when this view is drawn, so the camera's view has to
	// be asked for in between.
	namespace player_params
	{
		ref_params_t* current = nullptr; // Until the engine is done with the player's view.
		constexpr int ENOUGH_FRAMES = 10;
		int ignored = 0;

		// Only for functions that the engine calls while it draws a view. The parameters can be on the stack of the function that
		// draws all views.
		void KeepRequest()
		{
			uintptr_t here = 0;
			if (!current || (current != engine_params && reinterpret_cast<uintptr_t>(current) < reinterpret_cast<uintptr_t>(&here)))
				return;
			view->KeepRequest(*current);
			SetPlayerView(*current);
			current = nullptr;
		}

		// Between two frames.
		void Check()
		{
			if (!game->PlayingDemo() || !view->WasIgnored())
				ignored = 0;
			else if (++ignored == ENOUGH_FRAMES)
				Print("This game doesn't draw the camera while a demo plays. bxt_camera_status shows more about it.");
		}
	}

	void __cdecl V_CalcRefdef(ref_params_t* params)
	{
		player_params::current = nullptr;
		if (view->IsCameraNext(*params))
			MoveCamera();
		if (view->BeginView(*params, ThirdPerson()))
			return;

		next_V_CalcRefdef(params);
		if (!params->paused)
			view_seconds += params->frametime;
		SetPlayerView(*params);

		if (!engine_params)
			FindEngineParams(params);
		// Asks the engine for the view of the camera after this one.
		view->EndPlayerView(*params);
		player_params::current = params;
	}

	void __cdecl HUD_Shutdown()
	{
		// When the game closes, the plugin is unloaded only after Windows has stopped all other threads, which is too late
		// for finishing a video.
		StopRecording();
		next_HUD_Shutdown();
	}

	void __cdecl HUD_VidInit()
	{
		view->ForgetEntities();
		shown.reset();
		follower.Reset();
		for (auto& map : cameras)
			map.second.RestartAll();
		visible.clear();
		last_visible.clear();
		if (game->PlayingDemo()) {
			mixer->Reset();
			playback.NewLevel();
		} else {
			mixer->Restart();
			CloseMenu();
			// A new map or a loaded save, where the player has to be able to move.
			control::enabled = false;
		}
		next_HUD_VidInit();
	}

	void EndViews()
	{
		player_params::current = nullptr;
		view->EndFrame();
		view->NewFrame();
		if (!visible.empty())
			last_visible = std::move(visible);
		visible.clear();
		// A demo that is recorded gets this with every packet, and would play without the player's view.
		if (engine_params)
			engine_params->onlyClientDraw = 0;
	}

	void __cdecl HUD_Redraw(float time, int intermission)
	{
		// All views are drawn.
		EndViews();
		// While there's a video, the picture in the corner is a copy of it.
		int rectangle[4];
		if (recording->Active() && !game->video_waits && view->CornerRectangle(rectangle))
			recording->DrawPicture(rectangle, Camera::BORDER);
		next_HUD_Redraw(time, intermission);
	}

	void __cdecl HUD_Frame(double time)
	{
		// Also if there was no HUD.
		EndViews();
		player_params::Check();
		control::Demo();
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
		if (added && type != ET_TEMPENTITY && entity->index > 0)
			visible.insert(entity->index);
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
		player_params::KeepRequest();
		if (view->DrawingPlayer() || view->DrawingCamera())
			next_R_DrawParticles();
	}

	void __cdecl R_SetFrustum()
	{
		player_params::KeepRequest();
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
		if (!added) {
			if (const auto everywhere = view->CheckFarEntity(index)) {
				added = next_AddToFullPack(state, index, entity, host, host_flags, is_player, everywhere);
				if (added)
					view->AddedEntity(index, true);
			}
		}
		return added;
	}

	// The functions that Bunnymod XT doesn't hook, so they are hooked here.
	namespace effects
	{
		using AddEntity = int (*)(cl_entity_t*);
		using PlaySound = void (*)(TEMPENTITY*, float);

		void (__cdecl* original)(double, double, double, TEMPENTITY**, TEMPENTITY**, AddEntity, PlaySound);
		AddEntity engine_add_entity;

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
			original(frame_time, client_time, gravity, free_list, active_list, add_entity, play_sound);
		}
	}

	// The sounds of the whole level in demos. The game only puts the ones near the player there, so these are extra data for
	// the client library, which ignores what it doesn't know. That way they also play without this plugin.
	namespace demo_sounds
	{
		void (__cdecl* original)(int, unsigned char*);
		bool started = false;

		void WriteData(std::vector<unsigned char> data)
		{
			if (const auto client = game->Client())
				client->pDemoAPI->WriteBuffer(static_cast<int>(data.size()), data.data());
		}

		void Write(const SoundStart& sound)
		{
			if (started && view->SendsEverything())
				WriteData(PackSound(&sound));
		}

		// At the start it needs the sounds that are already playing in the background.
		void Update()
		{
			const bool record = view->SendsEverything();
			if (record && !started) {
				WriteData(PackSound(nullptr));
				for (const auto& sound : mixer->Remembered())
					WriteData(PackSound(&sound));
			}
			started = record;
		}

		void __cdecl Demo_ReadBuffer(int size, unsigned char* buffer)
		{
			SoundStart sound;
			switch (UnpackSound(buffer, size, sound)) {
			case PackedSound::OTHER:
				original(size, buffer);
				break;
			case PackedSound::START:
				mixer->Reset();
				break;
			case PackedSound::SOUND:
				mixer->ServerSound(sound, Now());
				break;
			}
		}
	}

	// The server only sends explosions and other effects to players nearby. This sends all of them for demos, and also
	// tells the mixer and the demo about all sounds.
	namespace server
	{
		void (*original_MessageBegin)(int, int, const float*, edict_t*);
		void (*original_EmitSound)(edict_t*, int, const char*, float, float, int, int);
		void (*original_EmitAmbientSound)(edict_t*, float*, const char*, float, float, int, int);
		bool tried_messages = false, tried_sounds = false;

		void MessageBegin(int destination, int type, const float* origin, edict_t* entity)
		{
			if (destination >= MSG_PVS && destination <= MSG_PAS_R && view->SendsEverything())
				destination = destination == MSG_PVS || destination == MSG_PAS ? MSG_BROADCAST : MSG_ALL;
			original_MessageBegin(destination, type, origin, entity);
		}

		void Send(const SoundStart& sound)
		{
			mixer->ServerSound(sound, Now());
			demo_sounds::Write(sound);
		}

		int Index(edict_t* entity)
		{
			const auto edicts = static_cast<edict_t*>(api->get_interface(plugin, "edicts"));
			return entity && edicts && entity >= edicts ? static_cast<int>(entity - edicts) : 0;
		}

		void EmitSound(edict_t* entity, int channel, const char* name, float volume, float attenuation, int flags, int pitch)
		{
			if (entity && name) {
				const auto& v = entity->v;
				float origin[3];
				for (int i = 0; i < 3; ++i)
					origin[i] = v.origin[i] + (v.mins[i] + v.maxs[i]) / 2;
				if (!IsForPlayer(name))
					Send({ Index(entity), channel, name, { origin[0], origin[1], origin[2] }, volume, attenuation, flags, pitch });
			}
			original_EmitSound(entity, channel, name, volume, attenuation, flags, pitch);
		}

		// These already go to everyone.
		void EmitAmbientSound(edict_t* entity, float* origin, const char* name, float volume, float attenuation, int flags, int pitch)
		{
			if (origin && name)
				Send({ Index(entity), CHAN_STATIC, name, { origin[0], origin[1], origin[2] }, volume, attenuation, flags, pitch });
			original_EmitAmbientSound(entity, origin, name, volume, attenuation, flags, pitch);
		}

		template<typename T>
		bool Hook(T* target, T* detour, T** original)
		{
			return target && api->hook(plugin, reinterpret_cast<void*>(target), reinterpret_cast<void*>(detour),
				reinterpret_cast<void**>(original));
		}

		void HookSounds()
		{
			const auto functions = static_cast<enginefuncs_t*>(api->get_interface(plugin, "enginefuncs"));
			if (tried_sounds || !functions)
				return;
			tried_sounds = true;
			const bool sounds = Hook(functions->pfnEmitSound, EmitSound, &original_EmitSound);
			const bool ambient = Hook(functions->pfnEmitAmbientSound, EmitAmbientSound, &original_EmitAmbientSound);
			if (!sounds || !ambient)
				Print("pfnEmitSound or pfnEmitAmbientSound couldn't be hooked in this game, so videos don't have all sounds.");
		}

		void HookMessages()
		{
			const auto functions = static_cast<enginefuncs_t*>(api->get_interface(plugin, "enginefuncs"));
			if (tried_messages || !functions)
				return;
			tried_messages = true;
			if (!Hook(functions->pfnMessageBegin, MessageBegin, &original_MessageBegin))
				Print("pfnMessageBegin couldn't be hooked in this game, so demos don't have all far effects.");
		}
	}

	// The sounds that the player's game starts, for example from their own weapon or from a demo.
	void __cdecl S_StartDynamicSound(int entity, int channel, void* sound, float* origin, float volume, float attenuation,
		int flags, int pitch)
	{
		// All sounds on the way at once would be loud.
		if (playback.Moving() && !(flags & STOP))
			return;
		next_S_StartDynamicSound(entity, channel, sound, origin, volume, attenuation, flags, pitch);

		// The first thing in there is the name. Negative channels are for the sounds of menus.
		char name[65] = {};
		if (channel < 0 || channel >= CHAN_NETWORKVOICE_BASE || !origin
			|| !api->read_memory(plugin, sound, name, 64) || !name[0] || IsForPlayer(name))
			return;
		mixer->ClientSound({ entity, channel, name, { origin[0], origin[1], origin[2] }, volume, attenuation, flags, pitch }, Now());
	}

	// What the weapons do on the player's side.
	namespace events
	{
		void (*original_PlaySound)(int, float*, int, const char*, float, float, int, int);
		void (*original_StopSound)(int, int, const char*);
		bool tried = false;

		void PlaySound(int entity, float* origin, int channel, const char* name, float volume, float attenuation, int flags, int pitch)
		{
			original_PlaySound(entity, origin, channel, name, volume, attenuation, flags, pitch);
			if (origin && name && !IsForPlayer(name))
				mixer->ClientSound({ entity, channel, name, { origin[0], origin[1], origin[2] }, volume, attenuation, flags, pitch }, Now());
		}

		void StopSound(int entity, int channel, const char* name)
		{
			original_StopSound(entity, channel, name);
			if (name)
				mixer->ClientSound({ entity, channel, name, {}, 0, 0, STOP, 100 }, Now());
		}

		void Hook()
		{
			const auto client = static_cast<cl_enginefunc_t*>(api->get_interface(plugin, "cl_enginefuncs"));
			if (tried || !client || !client->pEventAPI)
				return;
			tried = true;
			server::Hook(client->pEventAPI->EV_StopSound, StopSound, &original_StopSound);
			// Otherwise all of these are already in there.
			if (!next_S_StartDynamicSound)
				server::Hook(client->pEventAPI->EV_PlaySound, PlaySound, &original_PlaySound);
		}
	}

	bool MenuOpen();
	void MoveMenuPointer(cl_enginefunc_t& client, const Vec3& turned);

	// Moving the camera instead of the player.
	namespace control
	{
		void (__cdecl* original)(float, usercmd_t*, int);
		unsigned short player_buttons = 0;
		bool mouse_started = false;
		StillPointer still;

		void Move(Place& placed, const usercmd_t& cmd, float frame_time)
		{
			const float angles[] = { placed.angles.x, placed.angles.y, placed.angles.z };
			float forward[3], right[3], up[3];
			AngleVectors(angles, forward, right, up);
			// Up and down are the same as in water, but they always go straight up and down.
			float vertical = cmd.upmove;
			const float speed = std::max({ std::abs(cmd.forwardmove), std::abs(cmd.sidemove), DEFAULT_SPEED });
			if (cmd.buttons & IN_JUMP)
				vertical += speed;
			if (cmd.buttons & IN_DUCK)
				vertical -= speed;
			// Loading can take long, and the camera shouldn't jump after it.
			const float time = std::min(std::max(frame_time, 0.0f), 0.1f) * Number(cvars.speed, MIN_SPEED, MAX_SPEED);
			placed.origin.x += (forward[0] * cmd.forwardmove + right[0] * cmd.sidemove) * time;
			placed.origin.y += (forward[1] * cmd.forwardmove + right[1] * cmd.sidemove) * time;
			placed.origin.z += (forward[2] * cmd.forwardmove + right[2] * cmd.sidemove + vertical) * time;
		}

		void Turn(cl_enginefunc_t& client, Place& placed, float frame_time, usercmd_t* cmd)
		{
			// The game turns the camera as if it was the player, with the same sensitivity and limits.
			auto& angles = placed.angles;
			float player[3], turned[] = { angles.x, angles.y, 0 };
			client.GetViewAngles(player);
			client.SetViewAngles(turned);
			original(frame_time, cmd, 1);
			client.GetViewAngles(turned);
			client.SetViewAngles(player);
			angles = { turned[0], turned[1], 0 };
		}

		// The movement from the keys that are held now.
		usercmd_t Keys()
		{
			const auto pressed = [](const char* command) {
				return std::any_of(held.begin(), held.end(), [&](const auto& key) { return key.second == command; });
			};
			usercmd_t cmd = {};
			float forward = static_cast<float>(pressed("+forward") - pressed("+back"));
			float side = static_cast<float>(pressed("+moveright") - pressed("+moveleft"));
			// The same speed in all directions.
			const float speed = DEFAULT_SPEED * (pressed("+speed") ? 0.3f : 1) / (forward != 0 && side != 0 ? std::sqrt(2.0f) : 1);
			cmd.forwardmove = forward * speed;
			cmd.sidemove = side * speed;
			if (pressed("+jump"))
				cmd.buttons |= IN_JUMP;
			if (pressed("+duck"))
				cmd.buttons |= IN_DUCK;
			return cmd;
		}

		// With the mouse, while a demo plays.
		void TurnInDemo(cl_enginefunc_t& client, Place& placed, double now)
		{
			// Then the game has already used the mouse.
			if (std::exchange(turned_by_engine, false)) {
				mouse_started = false;
				return;
			}
			auto& angles = placed.angles;
			const auto old = angles;
			usercmd_t unused = {};
			Turn(client, placed, 0, &unused);
			const bool turned = angles.x != old.x || angles.y != old.y;

			// Some versions of the game don't use the mouse in demos.
			int x = 0, y = 0;
			if (turned && mouse == Mouse::UNKNOWN)
				mouse = Mouse::GAME;
			if (mouse == Mouse::GAME || !in_game || !MovePointer(client.GetWindowCenterX(), client.GetWindowCenterY(), x, y)) {
				mouse_started = false;
				return;
			}
			// The first time only puts the pointer in the middle.
			if (!std::exchange(mouse_started, true)) {
				still = {};
				return;
			}
			if (!still.Correct(x, y, now))
				return;
			mouse = Mouse::OWN;
			const auto setting = [&](const char* name) { return client.pfnGetCvarFloat(const_cast<char*>(name)); };
			const float speed = setting("sensitivity");
			angles.y -= setting("m_yaw") * speed * x;
			angles.y -= 360 * std::floor((angles.y + 180) / 360);
			angles.x = std::min(std::max(angles.x + setting("m_pitch") * speed * y, -89.0f), 89.0f);
		}

		// Not every engine asks for the player's keys while a demo plays, so this does. It uses the real time, because the
		// demo can be paused.
		void Demo()
		{
			static double last = 0;
			const double now = Now();
			const auto frame_time = static_cast<float>(std::min(now - last, 0.1));
			last = now;
			const auto client = game->Client();
			if (!original || !client || !game->PlayingDemo())
				return;
			if (MenuOpen()) {
				Place pointer = {};
				TurnInDemo(*client, pointer, now);
				MoveMenuPointer(*client, pointer.angles);
				return;
			}
			const auto placed = enabled ? Selected() : nullptr;
			if (!placed)
				return;
			// The demo also has the keys of the player who recorded it, so the game's own movement isn't used.
			Move(placed->place, Keys(), frame_time);
			TurnInDemo(*client, placed->place, now);
		}

		// The player stands still, and keeps ducking if they did before.
		void StopPlayer(usercmd_t& cmd)
		{
			cmd.forwardmove = cmd.sidemove = cmd.upmove = 0;
			cmd.buttons = player_buttons & IN_DUCK;
			cmd.impulse = 0;
			cmd.weaponselect = 0;
		}

		void __cdecl CL_CreateMove(float frame_time, usercmd_t* cmd, int active)
		{
			const auto client = game->Client();
			const auto placed = enabled && active && client ? Selected() : nullptr;
			const bool demo = game->PlayingDemo();
			engine_asks = demo && active;
			if (active && client && MenuOpen()) {
				float player[3];
				client->GetViewAngles(player);
				Place pointer = {};
				Turn(*client, pointer, frame_time, cmd);
				MoveMenuPointer(*client, pointer.angles);
				turned_by_engine = demo;
				if (enabled)
					StopPlayer(*cmd);
				for (int i = 0; i < 3; ++i)
					cmd->viewangles[i] = player[i];
				return;
			}
			if (demo && placed) {
				turned_by_engine = true;
				Turn(*client, placed->place, frame_time, cmd);
				return;
			}
			if (!placed) {
				original(frame_time, cmd, active);
				if (!enabled)
					player_buttons = cmd->buttons;
				return;
			}

			float player[3];
			client->GetViewAngles(player);
			Turn(*client, placed->place, frame_time, cmd);
			Move(placed->place, *cmd, frame_time);

			StopPlayer(*cmd);
			for (int i = 0; i < 3; ++i)
				cmd->viewangles[i] = player[i];
		}
	}

	// The keys that go to the menu and not to the game.
	namespace menu_keys
	{
		constexpr double SAME_MOMENT = 0.5;
		int last = 0; // The last key before the menu was open, which may have opened it.
		double last_time = 0;
		int opened_with = 0;
		std::string new_open_key; // Chosen in the menu.
		bool shift = false;
		// The game shouldn't see that these are released.
		std::set<int> taken;

		bool ConsoleOpen();
		void Give(int key, bool closes);
		void Release(int key);

		// Returns false if the game should get it.
		bool Take(int key, int down)
		{
			if (key == K_SHIFT)
				shift = down != 0;
			if (!down) {
				Release(key);
				return taken.erase(key) != 0;
			}
			if (!MenuOpen() || ConsoleOpen()) {
				last = key;
				last_time = Now();
				return false;
			}
			if (key == '`' || key == '~') {
				CloseMenu();
				return false;
			}
			taken.insert(key);
			// There's no console now, so the mouse is for the menu.
			control::in_game = true;
			Give(key, key == opened_with || (!new_open_key.empty() && KeyName(key) == new_open_key));
			return true;
		}
	}

	namespace demo
	{
		std::string name; // For starting it again.

		double* clock = nullptr; // The engine's time, see ClockFinder.
		// The engine's time is behind the real one by this, only while it draws a frame.
		double behind = 0;
		bool changed = false;
		double last_time = 0;

		Playback::State State()
		{
			Playback::State state;
			const auto client = game->Client();
			state.playing = game->PlayingDemo();
			if (!state.playing)
				return state;
			const auto player = client->GetLocalPlayer();
			state.time = client->GetClientTime();
			state.ready = player && player->curstate.messagenum > 0 && state.time > 0;
			return state;
		}

		void FindClock(float passed, int& result)
		{
			static ClockFinder finder([](uintptr_t address, void* out, size_t size) {
				return api->read_memory(plugin, reinterpret_cast<void*>(address), out, size) != 0;
			});
			if (!finder.Started()) {
				const EngineCode function("engine:Host_FilterTime");
				if (function.rest) {
					auto code = function.moved;
					const auto rest = EngineCode::Read(function.rest, 640);
					code.insert(code.end(), rest.begin(), rest.end());
					finder.Start(code, function.engine, function.engine_size);
				}
			}
			finder.Before();
			result = next_Host_FilterTime(passed);
			clock = reinterpret_cast<double*>(finder.After(passed));
			if (clock)
				last_time = *clock;
		}

		// How far a demo is depends on the engine's time. So for a pause that time stands still in every frame, and the
		// real one continues when the engine checks if it's time for the next frame.
		int __cdecl Host_FilterTime(float passed)
		{
			int run = 0;
			if (!clock) {
				FindClock(passed, run);
				return run;
			}
			if (changed)
				*clock += behind;
			changed = false;
			run = next_Host_FilterTime(passed);
			if (!run)
				return run;

			const double time = *clock;
			const double real = std::min(std::max(time - last_time, 0.0), 1.0);
			last_time = time;
			const auto state = State();
			const bool moving = playback.Moving();
			const double wanted = playback.Step(real, state);
			if (moving && !playback.Moving())
				mixer->Restart();
			game->video_waits = playback.Paused() || playback.Moving();
			if (!state.playing && !playback.Moving()) {
				// The time shouldn't go back for the engine after a demo.
				if (behind < 0) {
					*clock -= behind;
					last_time = *clock;
				}
				behind = 0;
				return run;
			}
			behind += real - wanted;
			*clock = time - behind;
			changed = true;
			if (wanted != real)
				if (const auto frame_time = static_cast<double*>(api->get_interface(plugin, "engine:host_frametime")))
					*frame_time = std::max(wanted, 0.00001); // The engine may divide by it.
			return run;
		}

		void Started(const std::string& new_name)
		{
			name = new_name;
			playback.NewDemo();
		}

		void __cdecl Cbuf_AddText(const char* text)
		{
			const std::string command = text ? text : "";
			if (command.compare(0, 9, "playdemo ") == 0) {
				const auto start = command.find_first_not_of(" \t\"", 9);
				const bool quoted = start != std::string::npos && command[start - 1] == '"';
				const auto end = command.find_first_of(quoted ? "\"\r\n" : " \t\";\r\n", start);
				if (start != std::string::npos)
					Started(command.substr(start, end == std::string::npos ? end : end - start));
			}
			next_Cbuf_AddText(text);
		}

		// The name of the demo, if that was the last command.
		std::string LastCommand()
		{
			const auto client = game->Client();
			if (!client || !client->Cmd_Argc || client->Cmd_Argc() < 2)
				return "";
			const std::string command = client->Cmd_Argv(0);
			return command == "playdemo" ? client->Cmd_Argv(1) : "";
		}

		void __cdecl Cbuf_Execute()
		{
			next_Cbuf_Execute();
			// For the ways that don't use Cbuf_AddText().
			const auto last = LastCommand();
			if (!last.empty())
				name = last;
		}

		constexpr int ESCAPE = 27, CONSOLE = '`';
		bool game_got_key = false, ever_got_key = false;

		// The command of a key that moves the camera, for engines that don't tell the game about keys.
		std::string Movement(int key)
		{
			static const std::map<int, std::string> names = {
				{ ' ', "SPACE" }, { 128, "UPARROW" }, { 129, "DOWNARROW" }, { 130, "LEFTARROW" }, { 131, "RIGHTARROW" },
				{ 132, "ALT" }, { 133, "CTRL" }, { 134, "SHIFT" },
			};
			const auto it = names.find(key);
			const auto name = it != names.end() ? it->second : std::string(1, static_cast<char>(std::toupper(key & 0x7F)));
			const auto client = game->Client();
			for (const auto command : { "+forward", "+back", "+moveleft", "+moveright", "+jump", "+duck", "+speed" }) {
				std::string bound;
				if (const auto text = client ? client->Key_LookupBinding(command) : nullptr)
					bound = text;
				for (auto& letter : bound)
					letter = static_cast<char>(std::toupper(static_cast<unsigned char>(letter)));
				if (bound == name)
					return command;
			}
			return "";
		}

		// Without this, the engine opens the menu for every key while a demo plays. bxt_allow_keypresses_in_demo does
		// the same, but then the player would have to know about it.
		void __cdecl Key_Event(int key, int down)
		{
			// Also if the console was opened in the meantime.
			if (!down)
				control::held.erase(key);
			if (menu_keys::Take(key, down))
				return;
			const auto playing = static_cast<int*>(api->get_interface(plugin, "engine:demoplayback"));
			if (!playing || !*playing || !game->PlayingDemo()) {
				next_Key_Event(key, down);
				return;
			}
			const int value = *playing;
			*playing = 0;
			game_got_key = false;
			next_Key_Event(key, down);
			*playing = value;
			// The engine only gives keys to the game when there's no console or menu, and these two open or close them.
			if (down) {
				control::in_game = (game_got_key || !ever_got_key) && key != ESCAPE && key != CONSOLE;
				if (!ever_got_key)
					control::held[key] = Movement(key);
			}
		}

		int __cdecl HUD_Key_Event(int down, int key, const char* binding)
		{
			game_got_key = ever_got_key = true;
			// Only if Key_Event() wasn't found, or if this version of the game is wrong about the console.
			if (down && MenuOpen()) {
				menu_keys::Give(key, binding && std::strcmp(binding, "bxt_camera_menu") == 0);
				return 0;
			}
			if (down && binding && *binding)
				control::held[key] = binding;
			return next_HUD_Key_Event(down, key, binding);
		}
	}
	using demo::Host_FilterTime;
	using demo::Cbuf_Execute;
	using demo::Cbuf_AddText;
	using demo::Key_Event;
	using demo::HUD_Key_Event;

	struct ClientHook
	{
		const char* name;
		void* detour;
		void** original;
		void* target;
	};

	ClientHook client_hooks[] = {
		{ "HUD_TempEntUpdate", reinterpret_cast<void*>(effects::HUD_TempEntUpdate), reinterpret_cast<void**>(&effects::original), nullptr },
		{ "CL_CreateMove", reinterpret_cast<void*>(control::CL_CreateMove), reinterpret_cast<void**>(&control::original), nullptr },
		{ "Demo_ReadBuffer", reinterpret_cast<void*>(demo_sounds::Demo_ReadBuffer), reinterpret_cast<void**>(&demo_sounds::original), nullptr },
	};
	auto& effects_hook = client_hooks[0];
	auto& control_hook = client_hooks[1];
	bool tried_client_hooks = false;

	void HookClient()
	{
		if (tried_client_hooks)
			return;
		tried_client_hooks = true;
		for (auto& hook : client_hooks) {
			hook.target = api->symbol(plugin, "client", hook.name);
			if (hook.target && !api->hook(plugin, hook.target, hook.detour, hook.original))
				hook.target = nullptr;
		}
	}

	// The game can load its client library again.
	void UnhookClient()
	{
		for (auto& hook : client_hooks) {
			if (hook.target)
				api->unhook(plugin, hook.target);
			hook.target = nullptr;
		}
		tried_client_hooks = false;
	}

	void StopRecording();

	void __cdecl HUD_Init()
	{
		// The game may have a new window after this.
		StopRecording();
		UnhookClient();
		HookClient();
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
		FUNCTION("client", HUD_Shutdown, nullptr),
		FUNCTION("client", HUD_VidInit, nullptr),
		FUNCTION("client", HUD_Redraw, "there is no picture"),
		FUNCTION("client", HUD_Frame, nullptr),
		FUNCTION("client", HUD_DrawTransparentTriangles, "the picture also has what other plugins draw"),
		FUNCTION("client", HUD_Key_Event, nullptr),
		FUNCTION("client", HUD_AddEntity, "you can see far entities through the sky"),
		FUNCTION("engine", V_FadeAlpha, "the picture has the screen fade"),
		FUNCTION("engine", R_DrawViewModel, "the picture can have your weapon"),
		FUNCTION("engine", R_PreDrawViewModel, nullptr),
		FUNCTION("engine", R_DrawParticles, nullptr),
		FUNCTION("engine", R_SetFrustum, "bxt_camera_fov doesn't work"),
		FUNCTION("engine", Host_FilterTime, "demos can't be paused and moved"),
		FUNCTION("engine", Cbuf_Execute, nullptr),
		FUNCTION("engine", Cbuf_AddText, nullptr),
		FUNCTION("engine", Key_Event, "keys open the menu while a demo plays"),
		FUNCTION("engine", S_StartDynamicSound, "videos of demos only have sounds if bxt_camera_demo_everything was on"),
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
		if (!effects_hook.target)
			Print("HUD_TempEntUpdate couldn't be hooked in this game, so there are no far effects.");
	}

	std::string LoadedMap()
	{
		const auto map = Map();
		if (map.empty())
			Print("Load a map first.");
		return map;
	}

	std::string NumberText(double number)
	{
		char text[32];
		std::snprintf(text, sizeof(text), "%g", std::round(number * 1000) / 1000);
		return text;
	}

	void SetNumber(bxt_cvar* cvar, float number)
	{
		api->cvar_set(plugin, cvar, NumberText(number).c_str());
	}

	// Every camera has its own settings, and variables such as bxt_camera_fov are the ones of the selected camera. This is called before
	// another one gets selected, and in every frame because the map can also change.
	int settings_owner = 0;

	void UpdateSettings()
	{
		const auto placed = Selected();
		const bool other = placed && placed->id != settings_owner;
		settings_owner = placed ? placed->id : 0;
		if (!placed)
			return;
		if (other)
			SetNumber(cvars.fov, placed->fov);
		else
			placed->fov = Number(cvars.fov, MIN_FOV, MAX_FOV);
		const bool waited = placed->settings.wait != 0;
		for (const auto& setting : follow_settings) {
			auto& value = placed->settings.*setting.value;
			if (other)
				SetNumber(setting.cvar, value);
			else
				value = Number(setting.cvar, setting.min, setting.max);
		}
		if (!waited && placed->settings.wait != 0) {
			placed->Restart();
			follower.Reset();
		}
	}

	FollowSettings DefaultSettings()
	{
		FollowSettings settings;
		for (const auto& setting : follow_settings)
			settings.*setting.value = Number(setting.standard, setting.min, setting.max);
		return settings;
	}

	// The same, but the camera's own one is right and not the variable.
	void ShowSettings()
	{
		settings_owner = 0;
		UpdateSettings();
	}

	PlacedCamera* FindCamera()
	{
		if (LoadedMap().empty())
			return nullptr;
		UpdateSettings();
		const auto placed = Selected();
		if (!placed)
			Print("There's no camera on this map. bxt_camera_place places one.");
		return placed;
	}

	void PrintPlace(const std::string& what, const Place& placed)
	{
		char text[256];
		std::snprintf(text, sizeof(text), "%s To put it here again: bxt_camera_set %.2f %.2f %.2f %.2f %.2f", what.c_str(),
			placed.origin.x, placed.origin.y, placed.origin.z, placed.angles.x, placed.angles.y);
		Print(text);
	}

	void AddCamera(CameraList& list, const std::string& name, const Place& place)
	{
		UpdateSettings();
		list.Add(name, place, Number(cvars.fov, MIN_FOV, MAX_FOV), DefaultSettings());
		UpdateSettings();
	}

	// Also tells it.
	bool IsLocked(const PlacedCamera* camera)
	{
		if (!camera || !camera->locked)
			return false;
		Print("The camera \"" + camera->name + "\" is locked. bxt_camera_lock unlocks it.");
		return true;
	}

	bool PlaceSelected(const Place& place)
	{
		const auto map = LoadedMap();
		if (map.empty())
			return false;
		auto& list = cameras[map];
		if (IsLocked(list.Selected()))
			return false;
		if (const auto placed = list.Selected())
			placed->Put(place);
		else
			AddCamera(list, list.FreeName(), place);
		glide.Stop();
		PrintPlace(list.All().size() > 1 ? "Placed the camera \"" + list.Selected()->name + "\"." : "Placed the camera.", place);
		if (!Enabled(cvars.show))
			Print("Its view is hidden, bxt_camera 1 shows it.");
		TellMissing();
		return true;
	}

	void BXT_CALL PlaceCommand(bxt_plugin*, int, const char* const*, void*)
	{
		auto placed = player_view;
		placed.angles.z = 0;
		PlaceSelected(placed);
	}

	void BXT_CALL SetCommand(bxt_plugin*, int argc, const char* const* argv, void*)
	{
		float values[5];
		bool valid = argc == 5;
		for (int i = 0; i < 5 && valid; ++i) {
			char* end;
			values[i] = std::strtof(argv[i], &end);
			valid = end != argv[i] && !*end && std::abs(values[i]) <= 100000;
		}
		if (!valid) {
			Print("Usage: bxt_camera_set <x> <y> <z> <pitch> <yaw>");
			return;
		}
		PlaceSelected({ { values[0], values[1], values[2] }, { values[3], values[4], 0 } });
	}

	void BXT_CALL StatusCommand(bxt_plugin*, int, const char* const*, void*)
	{
		const auto client = game->Client();
		const auto map = Map();
		const auto placed = Selected();
		Print("Game: " + std::to_string(api->build_number ? api->build_number(plugin) : 0) + ", map: " + (map.empty() ? "none" : map)
			+ ", camera on this map: " + (placed ? "yes, \"" + placed->name + "\" of " + std::to_string(cameras[map].All().size()) : "no")
			+ ", demo: " + (game->PlayingDemo() ? "yes" : "no") + ", spectator: " + (client && client->IsSpectateOnly() ? "yes" : "no")
			+ ", waits: " + (game->video_waits ? "yes" : "no") + ", clock: " + (demo::clock ? "yes" : "no"));
		Print(view->Status() + "\nParameters: " + (engine_params ? "kept" : "on the stack")
			+ ", keys in demos: " + (control::engine_asks ? "yes" : "no")
			+ ", mouse: " + std::to_string(static_cast<int>(control::mouse)) + ", in the game: " + (control::in_game ? "yes" : "no")
			+ ", keys from the game: " + (demo::ever_got_key ? "yes" : "no")
			+ ", ground: " + std::to_string(player_ground.value) + " of " + std::to_string(player_ground.least) + " to "
			+ std::to_string(player_ground.most) + ", feet: " + NumberText(player_feet));
	}

	void Zoom(float direction)
	{
		const float step = Number(cvars.fov_step, 0.1f, MAX_FOV);
		const float fov = Number(cvars.fov, MIN_FOV, MAX_FOV) + direction * step;
		SetNumber(cvars.fov, std::min(std::max(fov, MIN_FOV), MAX_FOV));
	}

	void BXT_CALL ZoomInCommand(bxt_plugin*, int, const char* const*, void*)
	{
		Zoom(-1);
	}

	void BXT_CALL ZoomOutCommand(bxt_plugin*, int, const char* const*, void*)
	{
		Zoom(1);
	}

	// Returns false and says why if there's no demo that can be controlled.
	bool HasDemo()
	{
		if (!game->PlayingDemo()) {
			Print("This only works while a demo plays.");
			return false;
		}
		if (!demo::clock) {
			Print("The time of this game wasn't found, so demos can't be paused and moved.");
			return false;
		}
		return true;
	}

	void BXT_CALL DemoPauseCommand(bxt_plugin*, int, const char* const*, void*)
	{
		if (HasDemo())
			playback.Pause();
	}

	void MoveDemo(int argc, const char* const* argv, float direction, const char* usage)
	{
		float seconds = DEFAULT_DEMO_SECONDS;
		if (argc > 0) {
			char* end;
			seconds = std::strtof(argv[0], &end);
			if (argc > 1 || end == argv[0] || *end || !(seconds > 0) || seconds > 100000) {
				Print(usage);
				return;
			}
		}
		if (!HasDemo())
			return;
		if (direction < 0 && demo::name.empty()) {
			Print("To go back, start the demo with playdemo <name>.");
			return;
		}
		if (playback.Move(seconds * direction, demo::State()))
			api->run(plugin, ("playdemo \"" + demo::name + "\"").c_str());
	}

	void BXT_CALL DemoForwardCommand(bxt_plugin*, int argc, const char* const* argv, void*)
	{
		MoveDemo(argc, argv, 1, "Usage: bxt_camera_demo_forward [seconds]");
	}

	void BXT_CALL DemoBackCommand(bxt_plugin*, int argc, const char* const* argv, void*)
	{
		MoveDemo(argc, argv, -1, "Usage: bxt_camera_demo_back [seconds]");
	}

	std::string FollowText(const Follow& follow)
	{
		if (follow.mode == Follow::Mode::OFF)
			return "";
		return (follow.mode == Follow::Mode::LOOK ? "looks at " : "moves behind ")
			+ (follow.entity ? "entity " + std::to_string(follow.entity) + " (" + follow.model + ")" : "the player");
	}

	void StopControl()
	{
		if (!control::enabled)
			return;
		control::enabled = false;
		if (const auto placed = Selected())
			PrintPlace("You control the player again.", placed->place);
		else
			Print("You control the player again.");
	}

	void BXT_CALL ControlCommand(bxt_plugin*, int, const char* const*, void*)
	{
		if (control::enabled) {
			StopControl();
			return;
		}
		if (!FindCamera() || IsLocked(Selected()))
			return;
		if (Selected()->follow.mode == Follow::Mode::BEHIND) {
			Print("This camera " + FollowText(Selected()->follow) + ", so you can't control it. bxt_camera_follow off stops that.");
			return;
		}
		if (!Enabled(cvars.show)) {
			Print("The camera's view is hidden, bxt_camera 1 shows it.");
			return;
		}
		if (!control_hook.target) {
			Print("CL_CreateMove couldn't be hooked in this game, so the camera can't be controlled.");
			return;
		}
		control::enabled = true;
		control::mouse = control::Mouse::UNKNOWN;
		Print("You control the camera. Move and look around like the player, jump goes up and duck goes down. "
			"Run bxt_camera_control again to stop.");
	}

	void BXT_CALL SwitchCommand(bxt_plugin*, int, const char* const*, void*)
	{
		if (!whole_screen) {
			if (!FindCamera())
				return;
			if (!Enabled(cvars.show)) {
				Print("The camera's view is hidden, bxt_camera 1 shows it.");
				return;
			}
		}
		whole_screen = !whole_screen;
		Print(whole_screen ? "The whole screen shows the camera's view. Run bxt_camera_switch again for the player's view."
			: "The whole screen shows the player's view.");
	}

	// The one that the game runs from, such as valve.
	std::filesystem::path GameFolder()
	{
		const auto client = game->Client();
		const auto name = client ? client->pfnGetGameDirectory() : nullptr;
		return std::filesystem::path(name && *name ? name : "valve");
	}

	std::string DateText()
	{
		char text[64];
		const auto now = std::time(nullptr);
		std::strftime(text, sizeof(text), "%Y-%m-%d_%H-%M-%S", std::localtime(&now));
		return text;
	}

	bool RecordingDemo()
	{
		const auto client = game->Client();
		return client && client->pDemoAPI->IsRecording();
	}

	std::string JoinName(int argc, const char* const* argv);

	// Demos have their own folder, inside of the one of the game.
	constexpr char DEMO_FOLDER[] = "demos";

	void BXT_CALL DemoRecordCommand(bxt_plugin*, int argc, const char* const* argv, void*)
	{
		if (RecordingDemo()) {
			api->run(plugin, "stop");
			Print("The demo is recorded.");
			return;
		}
		if (LoadedMap().empty())
			return;
		if (game->PlayingDemo()) {
			Print("A demo is playing now.");
			return;
		}
		auto name = JoinName(argc, argv);
		if (name.empty()) {
			name = Map() + "_" + DateText();
			std::replace(name.begin(), name.end(), '.', '_');
		}
		if (!SavedCameras::ValidName(name) || name.find_first_of("/:*?<>|;.") != std::string::npos) {
			Print("Usage: bxt_camera_demo_record [name], where the name can be used for a file");
			return;
		}
		std::error_code error;
		const auto demos = GameFolder() / DEMO_FOLDER;
		std::filesystem::create_directories(demos, error);
		if (!std::filesystem::is_directory(demos, error)) {
			Print("This folder couldn't be made: " + demos.u8string());
			return;
		}
		if (std::filesystem::exists(demos / (name + ".dem"), error)) {
			Print("There's already a demo with this name.");
			return;
		}
		const auto path = std::string(DEMO_FOLDER) + "/" + name;
		api->run(plugin, ("record \"" + path + "\"").c_str());
		Print("Recording the demo " + path + ". Run bxt_camera_demo_record again to stop.");
	}

	// Names can have spaces, with or without quotes.
	std::string JoinName(int argc, const char* const* argv)
	{
		std::string name;
		for (int i = 0; i < argc; ++i)
			name += (i > 0 ? " " : "") + std::string(argv[i]);
		return name;
	}

	void BXT_CALL AddCommand(bxt_plugin*, int argc, const char* const* argv, void*)
	{
		const auto map = LoadedMap();
		if (map.empty())
			return;
		auto& list = cameras[map];
		auto name = JoinName(argc, argv);
		if (name.empty())
			name = list.FreeName();
		if (!SavedCameras::ValidName(name)) {
			Print("Usage: bxt_camera_add [name]");
			return;
		}
		if (list.HasName(name)) {
			Print("There's already a camera with the name \"" + name + "\" on this map.");
			return;
		}
		// Where the player looks from, which is the camera while they control it.
		auto place = control::enabled && list.Selected() ? list.Selected()->place : player_view;
		place.angles.z = 0;
		AddCamera(list, name, place);
		glide.Stop();
		selected_at = Now();
		PrintPlace("Added the camera \"" + name + "\" and selected it.", place);
		TellMissing();
	}

	// The view goes from what it shows now to the selected camera.
	void ShowSelected()
	{
		UpdateSettings();
		selected_at = Now();
		const float seconds = Number(cvars.select_time, 0, 60);
		if (shown)
			glide.Start(*shown, seconds);
	}

	void PrintCameras()
	{
		auto& list = cameras[Map()];
		std::string text = "Cameras on this map:";
		int number = 0;
		for (const auto& camera : list.All()) {
			char place[128];
			std::snprintf(place, sizeof(place), " at %.0f %.0f %.0f, field of view %g", camera.place.origin.x, camera.place.origin.y,
				camera.place.origin.z, camera.fov);
			text += "\n" + std::to_string(++number) + ". " + camera.name + place + (&camera == list.Selected() ? " (selected)" : "");
			const auto follow = FollowText(camera.follow);
			text += (follow.empty() ? "" : ", " + follow) + (camera.locked ? ", locked" : "");
		}
		Print(text);
	}

	void BXT_CALL SelectCommand(bxt_plugin*, int argc, const char* const* argv, void*)
	{
		const auto old = FindCamera();
		if (!old)
			return;
		const int old_id = old->id;
		const auto name = JoinName(argc, argv);
		if (!cameras[Map()].Select(name)) {
			Print(name.empty() ? "Usage: bxt_camera_select <name>" : "There's no camera with the name \"" + name + "\" on this map.");
			PrintCameras();
			return;
		}
		if (Selected()->id != old_id)
			ShowSelected();
	}

	void StepCamera(int direction)
	{
		if (!FindCamera())
			return;
		auto& list = cameras[Map()];
		if (list.All().size() < 2) {
			Print("There's only one camera on this map. bxt_camera_add adds another one.");
			return;
		}
		list.Step(direction);
		ShowSelected();
	}

	void BXT_CALL NextCommand(bxt_plugin*, int, const char* const*, void*)
	{
		StepCamera(1);
	}

	void BXT_CALL PreviousCommand(bxt_plugin*, int, const char* const*, void*)
	{
		StepCamera(-1);
	}

	void BXT_CALL ListCommand(bxt_plugin*, int, const char* const*, void*)
	{
		if (!FindCamera())
			return;
		PrintCameras();
	}

	void BXT_CALL RenameCommand(bxt_plugin*, int argc, const char* const* argv, void*)
	{
		const auto placed = FindCamera();
		if (!placed)
			return;
		const auto name = JoinName(argc, argv);
		if (!SavedCameras::ValidName(name)) {
			Print("Usage: bxt_camera_rename <name>");
			return;
		}
		const auto old = placed->name;
		if (cameras[Map()].Rename(name))
			Print("Renamed the camera \"" + old + "\" to \"" + name + "\".");
		else
			Print("There's already a camera with the name \"" + name + "\" on this map.");
	}

	void BXT_CALL LockCommand(bxt_plugin*, int, const char* const*, void*)
	{
		const auto placed = FindCamera();
		if (!placed)
			return;
		if (placed->locked) {
			placed->locked = false;
			Print("The camera \"" + placed->name + "\" isn't locked anymore.");
			return;
		}
		if (placed->follow.mode == Follow::Mode::BEHIND) {
			Print("This camera " + FollowText(placed->follow) + ", so it can't be locked. bxt_camera_follow off stops that.");
			return;
		}
		StopControl();
		placed->Lock();
		Print("Locked the camera \"" + placed->name + "\". It can't be moved or removed until you unlock it.");
	}

	void BXT_CALL RemoveCommand(bxt_plugin*, int, const char* const*, void*)
	{
		if (!FindCamera() || IsLocked(Selected()))
			return;
		StopControl();
		cameras[Map()].RemoveSelected();
		glide.Stop();
		UpdateSettings();
		selected_at = Now();
	}

	void ChangeSpeed(int direction)
	{
		const float speed = NextSpeed(Number(cvars.speed, MIN_SPEED, MAX_SPEED), direction);
		SetNumber(cvars.speed, speed);
		Print("The speed of the camera is " + NumberText(speed) + ".");
	}

	void BXT_CALL SpeedUpCommand(bxt_plugin*, int, const char* const*, void*)
	{
		ChangeSpeed(1);
	}

	void BXT_CALL SpeedDownCommand(bxt_plugin*, int, const char* const*, void*)
	{
		ChangeSpeed(-1);
	}

	SavedCamera ToSaved(const std::string& name, const PlacedCamera& camera)
	{
		const auto& place = camera.OwnPlace();
		SavedCamera result{ Map(), name, { place.origin.x, place.origin.y, place.origin.z, place.angles.x, place.angles.y, camera.fov } };
		for (const auto& setting : follow_settings)
			result.settings[setting.name] = camera.settings.*setting.value;
		if (camera.locked)
			result.settings["locked"] = 1;
		result.follow = camera.follow;
		return result;
	}

	Glide::View FromSaved(const SavedCamera& camera)
	{
		float values[6];
		for (int i = 0; i < 6; ++i)
			values[i] = static_cast<float>(camera.values[i]);
		return { { { values[0], values[1], values[2] }, { values[3], values[4], 0 } }, std::min(std::max(values[5], MIN_FOV), MAX_FOV) };
	}

	// What the file doesn't have stays as it is.
	void ApplySettings(const SavedCamera& from, PlacedCamera& camera)
	{
		for (const auto& setting : follow_settings) {
			const auto value = from.settings.find(setting.name);
			if (value != from.settings.end())
				camera.settings.*setting.value = std::min(std::max(static_cast<float>(value->second), setting.min), setting.max);
		}
		if (from.follow)
			camera.follow = *from.follow;
		camera.state = PlacedCamera::State::NEW;
		const auto locked = from.settings.find("locked");
		if (locked != from.settings.end() && locked->second != 0 && camera.follow.mode != Follow::Mode::BEHIND)
			camera.Lock();
		follower.Reset();
	}

	std::string Names(const std::vector<SavedCamera>& all)
	{
		std::string names;
		for (const auto& camera : all)
			names += (names.empty() ? "" : ", ") + camera.name;
		return names;
	}

	std::string NotSaved()
	{
		return "Nothing was saved, because this file couldn't be written: " + saved->Path().u8string();
	}

	void BXT_CALL SaveCommand(bxt_plugin*, int argc, const char* const* argv, void*)
	{
		const auto name = JoinName(argc, argv);
		if (!SavedCameras::ValidName(name)) {
			Print("Usage: bxt_camera_save <name>");
			return;
		}
		const auto placed = FindCamera();
		if (!placed)
			return;
		const bool ok = saved->Save({ ToSaved(name, *placed) });
		Print(ok ? "Saved the camera \"" + name + "\" for " + Map() + "." : NotSaved());
	}

	void BXT_CALL SaveAllCommand(bxt_plugin*, int, const char* const*, void*)
	{
		if (!FindCamera())
			return;
		std::vector<SavedCamera> all;
		for (const auto& camera : cameras[Map()].All())
			all.push_back(ToSaved(camera.name, camera));
		Print(saved->Save(all) ? "Saved all cameras of " + Map() + ": " + Names(all) : NotSaved());
	}

	void BXT_CALL LoadAllCommand(bxt_plugin*, int, const char* const*, void*)
	{
		const auto map = LoadedMap();
		if (map.empty())
			return;
		auto all = saved->All();
		all.erase(std::remove_if(all.begin(), all.end(), [&](const SavedCamera& camera) { return !SameName(camera.map, map); }), all.end());
		if (all.empty()) {
			Print("There are no saved cameras for " + map + ".");
			return;
		}
		StopControl();
		UpdateSettings();
		auto& list = cameras[map];
		bool any_locked = false;
		for (const auto& camera : all) {
			const auto loaded = FromSaved(camera);
			const auto same = std::find_if(list.All().begin(), list.All().end(), [&](const PlacedCamera& old) {
				return old.locked && SameName(old.name, camera.name);
			});
			if (same != list.All().end()) {
				any_locked = true;
				continue;
			}
			ApplySettings(camera, list.Set(camera.name, loaded.place, loaded.fov, DefaultSettings()));
		}
		ShowSettings();
		glide.Stop();
		selected_at = Now();
		Print("Loaded all cameras of " + map + ": " + Names(all));
		if (any_locked)
			Print("The locked ones stayed as they were.");
		TellMissing();
	}

	void BXT_CALL LoadCommand(bxt_plugin*, int argc, const char* const* argv, void*)
	{
		const auto map = LoadedMap();
		if (map.empty())
			return;
		const auto name = JoinName(argc, argv);

		std::string names, other_maps;
		for (const auto& camera : saved->All()) {
			const bool same_name = SameName(camera.name, name);
			if (!SameName(camera.map, map)) {
				if (same_name)
					other_maps += (other_maps.empty() ? "" : ", ") + camera.map;
				continue;
			}
			if (same_name) {
				const auto loaded = FromSaved(camera);
				if (!PlaceSelected(loaded.place))
					return;
				const auto placed = Selected();
				placed->fov = loaded.fov;
				ApplySettings(camera, *placed);
				ShowSettings();
				return;
			}
			names += (names.empty() ? "" : ", ") + camera.name;
		}

		if (name.empty())
			Print("Usage: bxt_camera_load <name>");
		else if (!other_maps.empty())
			Print("The camera \"" + name + "\" is for another map: " + other_maps + ".");
		else
			Print("There's no saved camera with the name \"" + name + "\".");
		Print(names.empty() ? "There are no saved cameras for " + map + "." : "Saved cameras for " + map + ": " + names);
	}

	std::string LowerText(bxt_cvar* cvar)
	{
		char text[32];
		api->cvar_string(plugin, cvar, text, sizeof(text));
		std::string lower(text);
		for (auto& letter : lower)
			letter = static_cast<char>(std::tolower(static_cast<unsigned char>(letter)));
		return lower;
	}

	std::string Time(double seconds)
	{
		const int whole = static_cast<int>(seconds);
		char text[32];
		std::snprintf(text, sizeof(text), "%d:%02d", whole / 60, whole % 60);
		return text;
	}

	// The console shows it once for each video.
	bool told_description = false;

	void TellDescription()
	{
		const auto description = told_description ? "" : recording->Description();
		if (description.empty())
			return;
		told_description = true;
		Print("The video is " + description + ".");
	}

	// Prints what's wrong and returns false if a setting isn't possible.
	bool ReadVideoSettings(VideoFormat& format)
	{
		format.fps = static_cast<int>(Number(cvars.record_fps, 10, 240));
		format.bitrate = static_cast<int>(Number(cvars.record_bitrate, 1, 200) * 1000000);
		format.quality = static_cast<int>(Number(cvars.record_quality, 0, 100));

		const auto encoder = LowerText(cvars.record_encoder);
		if (encoder == "auto")
			format.encoder = VideoFormat::Encoder::AUTO;
		else if (encoder == "gpu")
			format.encoder = VideoFormat::Encoder::GPU;
		else if (encoder == "nvenc")
			format.encoder = VideoFormat::Encoder::NVENC;
		else if (encoder == "cpu")
			format.encoder = VideoFormat::Encoder::CPU;
		else {
			Print("bxt_camera_record_encoder can be auto, gpu, nvenc or cpu.");
			return false;
		}

		const auto codec = LowerText(cvars.record_codec);
		format.h265 = codec == "h265";
		if (!format.h265 && codec != "h264") {
			Print("bxt_camera_record_codec can be h264 or h265.");
			return false;
		}
		return true;
	}

	void StopRecording()
	{
		if (!recording->Active())
			return;
		const auto path = recording->Path().u8string();
		const bool saved_video = recording->Stop();
		TellDescription();
		if (saved_video) {
			Print("Saved the video, " + Time(recording->Seconds()) + ": " + path);
			return;
		}
		const auto error = recording->Error();
		Print("The recording stopped because " + (error.empty() ? "the camera's view was never drawn" : error) + ".");
		if (!error.empty() && recording->Seconds() > 0)
			Print("What was recorded before that may be in " + path);
	}

	void BXT_CALL RecordCommand(bxt_plugin*, int argc, const char* const* argv, void*)
	{
		if (recording->Active()) {
			StopRecording();
			return;
		}
		if (!FindCamera())
			return;

		auto name = JoinName(argc, argv);
		if (name.empty()) {
			name = Map() + "_" + DateText();
		}
		if (!SavedCameras::ValidName(name) || name.find_first_of("/:*?<>|") != std::string::npos) {
			Print("Usage: bxt_camera_record [name], where the name can be used for a file");
			return;
		}

		std::error_code error;
		const auto videos = folder / "videos";
		std::filesystem::create_directories(videos, error);
		const auto path = videos / std::filesystem::u8path(name + ".mp4");
		if (std::filesystem::exists(path, error)) {
			Print("There's already a video with this name: " + path.u8string());
			return;
		}
		VideoFormat format;
		if (!ReadVideoSettings(format))
			return;
		told_description = false;
		recording->Start(path, format, static_cast<int>(Number(cvars.record_height, 0, 16384)),
			Enabled(cvars.record_sound) ? mixer.get() : nullptr);
		Print("Recording the camera's view. Run bxt_camera_record again to stop.");
	}

	bool StandsOnLevel()
	{
		auto above = player_head, below = player_head;
		below.z = player_feet - 2;
		return game->Trace(above, below) < 1;
	}

	bool FindTarget(int entity, Target& target)
	{
		if (entity != 0)
			return game->FindTarget(entity, target);
		target = {};
		target.center = player_head;
		target.yaw = player_view.angles.y;
		target.feet = player_feet;
		target.on_ground = player_in_water || (player_ground.Unknown() ? StandsOnLevel() : player_ground.OnGround());
		return true;
	}

	bool Sees(const PlacedCamera& camera, const Target& target)
	{
		bxt_screen screen;
		api->screen(plugin, &screen);
		const float aspect = screen.width > 0 ? static_cast<float>(screen.height) / screen.width : 0.75f;
		return InPicture(camera.place, camera.fov, aspect, target.center)
			&& (target.brush || game->Trace(camera.place.origin, target.center) == 1);
	}

	// Whether it can follow the target now, or still has to wait for it.
	bool StartsFollowing(PlacedCamera& camera, const Target& target)
	{
		using State = PlacedCamera::State;
		if (camera.state == State::FOLLOWS) {
			if (control::enabled)
				camera.start.origin = camera.place.origin;
			return true;
		}
		if (camera.state == State::NEW || control::enabled)
			camera.start = camera.place;
		if (camera.settings.wait == 0 && (camera.state == State::NEW || camera.settings.stop == FollowSettings::KEEP)) {
			camera.state = State::FOLLOWS;
		} else if (Sees(camera, target)) {
			camera.state = State::FOLLOWS;
			follower.Reset();
			// The target is at the edge of the picture, and the camera shouldn't jump to it.
			if (shown)
				glide.Start(*shown, std::max(Number(cvars.select_time, 0, 60), START_SECONDS));
		}
		return camera.state == State::FOLLOWS;
	}

	void MoveCamera()
	{
		const double now = Now();
		static double last = now;
		const double real = std::min(now - last, 0.25), passed = view_seconds;
		last = now;
		view_seconds = 0;
		const auto placed = Selected();
		if (!placed)
			return;
		UpdateSettings();

		auto& follow = placed->follow;
		if (follow.mode != Follow::Mode::OFF) {
			if (follow.entity == 0 || last_visible.count(follow.entity))
				follow.found = true;
			if (std::exchange(follower_camera, placed->id) != placed->id)
				follower.Reset();
			Target target;
			// If it's gone, the camera stays where it is.
			const bool found = follow.found && FindTarget(follow.entity, target) && target.model == follow.model;
			if (found && StartsFollowing(*placed, target)) {
				follower.Step(follow.mode, target, placed->settings, passed,
					[](const Vec3& from, const Vec3& to) { return game->Trace(from, to); }, placed->place);
			}
			const bool turns_back = placed->settings.stop == FollowSettings::RETURN;
			if (placed->Watch(found && Sees(*placed, target), passed) && turns_back && shown)
				glide.Start(*shown, std::max(Number(cvars.select_time, 0, 60), START_SECONDS));
		} else {
			follower_camera = 0;
		}
		// In a video, this has the time of the video.
		shown = glide.Step({ placed->place, placed->fov }, recording->Active() ? passed : real);
		view->Move(shown->place.origin, shown->place.angles, shown->fov);
	}

	// What is in the middle of this view, or 0. Parts of the level only count if there's nothing else.
	int FindAimed(const Place& from)
	{
		constexpr float MOST_DEGREES = 3;
		int best = 0;
		float best_score = 0;
		for (const int entity : last_visible) {
			Target target;
			const auto player = game->LocalPlayer();
			if ((player && player->index == entity) || !game->FindTarget(entity, target))
				continue;
			const float miss = MissAngle(from, target);
			if (miss > MOST_DEGREES || (!target.brush && game->Trace(from.origin, target.center) < 1))
				continue;
			const float x = target.center.x - from.origin.x, y = target.center.y - from.origin.y, z = target.center.z - from.origin.z;
			const float score = (target.brush ? 1000000 : 0) + miss * 10000 + std::sqrt(x * x + y * y + z * z);
			if (!best || score < best_score) {
				best = entity;
				best_score = score;
			}
		}
		return best;
	}

	// What the player sees on the screen.
	Place Aim(const PlacedCamera& camera)
	{
		return control::enabled || whole_screen ? camera.place : player_view;
	}

	void BXT_CALL FollowCommand(bxt_plugin*, int argc, const char* const* argv, void*)
	{
		const auto placed = FindCamera();
		if (!placed)
			return;
		const auto usage = [&] {
			Print("Usage: bxt_camera_follow <player | aim | entity number> [look | behind], or bxt_camera_follow off");
			const auto text = FollowText(placed->follow);
			Print(text.empty() ? "This camera doesn't follow anything." : "This camera " + text + ".");
		};
		const std::string what = argc > 0 ? argv[0] : "", how = argc > 1 ? argv[1] : "look";
		if (argc == 1 && what == "off") {
			placed->StopFollowing();
			Print("The camera doesn't follow anything now.");
			return;
		}
		char* end;
		const long number = std::strtol(what.c_str(), &end, 10);
		const bool is_number = !what.empty() && !*end && number > 0 && number < 4096;
		if (argc < 1 || argc > 2 || (how != "look" && how != "behind") || (what != "player" && what != "aim" && !is_number)) {
			usage();
			return;
		}

		if (how == "behind" && IsLocked(placed))
			return;

		Follow follow;
		follow.mode = how == "look" ? Follow::Mode::LOOK : Follow::Mode::BEHIND;
		if (what != "player") {
			follow.entity = is_number ? static_cast<int>(number) : FindAimed(Aim(*placed));
			Target target;
			if (follow.entity == 0) {
				Print("There's nothing where you are looking.");
				return;
			}
			// Other numbers could be too big for the engine.
			if (!last_visible.count(follow.entity) || !game->FindTarget(follow.entity, target)) {
				Print("Entity " + std::to_string(follow.entity) + " isn't near you or the camera now.");
				return;
			}
			follow.model = target.model;
		}
		// It waits where it is now.
		placed->state = PlacedCamera::State::NEW;
		placed->follow = follow;
		follower.Reset();
		if (shown)
			glide.Start(*shown, Number(cvars.select_time, 0, 60));
		Print("The camera " + FollowText(follow) + ".");
	}

	// What the menu shows and does. Most of it are the commands, whose answers it also shows.
	class GameMenuActions : public MenuActions
	{
	public:
		std::vector<std::string> Cameras() override
		{
			std::vector<std::string> names;
			for (const auto& camera : cameras[Map()].All())
				names.push_back(camera.name);
			return names;
		}

		int Selected() override
		{
			auto& list = cameras[Map()];
			return list.All().empty() ? 0 : static_cast<int>(list.Selected() - list.All().data());
		}

		void Select(int camera) override
		{
			const auto name = cameras[Map()].All()[camera].name;
			RunCommand(SelectCommand, { name.c_str() });
		}

		std::vector<Setting> Settings(MenuPage page) override
		{
			std::vector<Setting> settings;
			for (const auto& row : Rows(page)) {
				Setting setting;
				setting.name = row.name;
				setting.slider = row.values.empty();
				if (setting.slider) {
					setting.value = api->cvar_float(plugin, row.cvar);
					setting.text = NumberText(setting.value);
					setting.min = row.min;
					setting.max = row.max;
					setting.step = row.step;
				} else {
					setting.value = static_cast<float>(row.value);
					setting.text = row.values[row.value];
					setting.max = static_cast<float>(row.values.size() - 1);
				}
				settings.push_back(setting);
			}
			return settings;
		}

		std::string Set(MenuPage page, int setting, float value) override
		{
			const auto rows = Rows(page);
			if (setting >= static_cast<int>(rows.size()))
				return "";
			const auto& row = rows[setting];
			if (!row.values.empty())
				return row.choose(static_cast<int>(value));
			SetNumber(row.cvar, value);
			UpdateSettings();
			return "";
		}

		bool Recording() override
		{
			return recording->Active();
		}

		MenuDemo Demo() override
		{
			return !game->PlayingDemo() ? MenuDemo::NONE : playback.Paused() ? MenuDemo::PAUSED : MenuDemo::PLAYING;
		}

		bool RecordingDemo() override
		{
			return ::RecordingDemo();
		}

		bool Locked() override
		{
			const auto placed = ::Selected();
			return placed && placed->locked;
		}

		bool ShowsPicture() override
		{
			return Enabled(cvars.show);
		}

		std::string Run(MenuAction action) override
		{
			const auto placed = ::Selected();
			switch (action) {
			case MenuAction::ADD: return RunCommand(AddCommand);
			case MenuAction::PLACE: return RunCommand(PlaceCommand);
			case MenuAction::CONTROL: {
				// It can already be on from before the menu was opened.
				const auto text = control::enabled ? "" : RunCommand(ControlCommand);
				if (control::enabled)
					CloseMenu();
				return text;
			}
			case MenuAction::SWITCH: return RunCommand(SwitchCommand);
			case MenuAction::LOCK: return RunCommand(LockCommand);
			case MenuAction::PICTURE:
				SetNumber(cvars.show, Enabled(cvars.show) ? 0.0f : 1.0f);
				return "";
			case MenuAction::RECORD_DEMO: return RunCommand(DemoRecordCommand);
			case MenuAction::DEMO_BACK: return RunCommand(DemoBackCommand);
			case MenuAction::DEMO_PAUSE: return RunCommand(DemoPauseCommand);
			case MenuAction::DEMO_FORWARD: return RunCommand(DemoForwardCommand);
			case MenuAction::SAVE_ALL: return RunCommand(SaveAllCommand);
			case MenuAction::LOAD_ALL: return RunCommand(LoadAllCommand);
			case MenuAction::RECORD: return RunCommand(RecordCommand);
			case MenuAction::REMOVE: return RunCommand(RemoveCommand);
			case MenuAction::DEFAULTS:
				if (!placed)
					return "";
				placed->settings = DefaultSettings();
				ShowSettings();
				return "The camera has the default settings for following now.";
			case MenuAction::MAKE_DEFAULT:
				if (!placed)
					return "";
				for (const auto& setting : follow_settings)
					SetNumber(setting.standard, placed->settings.*setting.value);
				return "New cameras get these settings for following now.";
			default: return "";
			}
		}

		std::string Rename(const std::string& name) override
		{
			const auto text = RunCommand(RenameCommand, { name.c_str() });
			const auto placed = ::Selected();
			return placed && placed->name == name ? "" : text;
		}

		std::string Keys() override
		{
			return Text(cvars.menu_keys);
		}

		std::string Position() override
		{
			return Text(cvars.menu_position);
		}

		void SetPosition(const std::string& position) override
		{
			api->cvar_set(plugin, cvars.menu_position, position.c_str());
		}

		void SetKeys(const std::string& keys) override
		{
			api->cvar_set(plugin, cvars.menu_keys, keys.c_str());
		}

		std::string OpenKey() override
		{
			const auto client = game->Client();
			const auto key = client ? client->Key_LookupBinding("bxt_camera_menu") : nullptr;
			return key ? key : "";
		}

		void SetOpenKey(const std::string& key) override
		{
			const auto old = OpenKey();
			if (!old.empty() && !SameName(old, key))
				api->run(plugin, ("unbind \"" + old + "\"").c_str());
			menu_keys::opened_with = 0;
			menu_keys::new_open_key = key;
			api->run(plugin, ("bind \"" + key + "\" \"bxt_camera_menu\"").c_str());
		}

		size_t LongestName() override
		{
			return 32;
		}

	private:
		struct Row
		{
			std::string name;
			bxt_cvar* cvar;
			float min, max, step;
			// Otherwise there are these to choose from.
			std::vector<std::string> values;
			int value = 0;
			std::function<std::string(int)> choose;
		};

		static std::string RunCommand(bxt_command_fn command, std::vector<const char*> args = {})
		{
			std::string text;
			printed = &text;
			command(plugin, static_cast<int>(args.size()), args.data(), nullptr);
			printed = nullptr;
			// This is for copying it from the console.
			const auto start = text.find(" To put it here again:");
			if (start != std::string::npos)
				text.erase(start, text.find('\n', start) - start);
			std::replace(text.begin(), text.end(), '\n', ' ');
			return text;
		}

		static std::string Text(bxt_cvar* cvar)
		{
			std::string text(512, '\0');
			text.resize(std::min(api->cvar_string(plugin, cvar, &text[0], text.size()), text.size() - 1));
			return text;
		}

		static Row Switch(const char* name, bxt_cvar* cvar, const char* off = "Off", const char* on = "On")
		{
			return { name, cvar, 0, 1, 1, { off, on }, Enabled(cvar), [cvar](int value) {
				SetNumber(cvar, static_cast<float>(value));
				UpdateSettings();
				return std::string();
			} };
		}

		// The files are only read when the page is opened, and after recording one.
		static std::vector<Row> DemoRows()
		{
			constexpr double CLOSED_SECONDS = 0.5;
			static std::vector<DemoFile> demos;
			static std::set<std::string> open = { DEMO_FOLDER };
			static double last = -100;
			static bool recorded = false;
			const double now = Now();
			if (now - last > CLOSED_SECONDS || recorded != ::RecordingDemo())
				demos = FindDemos(GameFolder());
			last = now;
			recorded = ::RecordingDemo();

			std::vector<Row> rows;
			for (const auto& item : DemoTree(demos, open)) {
				const std::string indent(item.depth * 4, ' ');
				const auto path = item.path;
				if (!item.file) {
					const bool is_open = open.count(path) != 0;
					rows.push_back({ indent + (is_open ? "- " : "+ ") + item.name + "/", nullptr, 0, 0, 1,
						{ std::to_string(item.count) + (item.count == 1 ? " demo" : " demos") }, 0, [path](int) {
							if (!open.erase(path))
								open.insert(path);
							return std::string();
						} });
					continue;
				}
				const auto& file = *item.file;
				auto text = file.map + (file.seconds > 0 ? (file.map.empty() ? "" : ", ") + Time(file.seconds) : "");
				if (game->PlayingDemo() && SameName(demo::name, path))
					text = "Playing" + (text.empty() ? "" : ": " + text);
				rows.push_back({ indent + item.name, nullptr, 0, 0, 1, { text.empty() ? "Play" : text }, 0,
					[path](int) { return PlayDemo(path); } });
			}
			return rows;
		}

		static std::string PlayDemo(const std::string& name)
		{
			static std::string asked;
			static double asked_at = -100;
			constexpr double ASK_SECONDS = 5;
			if (!game->PlayingDemo() && (asked != name || Now() - asked_at > ASK_SECONDS)) {
				asked = name;
				asked_at = Now();
				return "This ends the game that you play now. Click again to play the demo \"" + name + "\".";
			}
			asked.clear();
			api->run(plugin, ("playdemo \"" + name + "\"").c_str());
			return "Starting the demo \"" + name + "\".";
		}

		static std::string SetFollow(int target)
		{
			const auto how = follow_mode == Follow::Mode::BEHIND ? "behind" : "look";
			if (target == 0)
				return RunCommand(FollowCommand, { "off" });
			if (target == 1)
				return RunCommand(FollowCommand, { "player", how });
			return RunCommand(FollowCommand, { "aim", how });
		}

		static std::string SetFollowMode(int value)
		{
			const auto placed = ::Selected();
			if (value && placed && placed->locked)
				return "This camera is locked, so it can only look at something.";
			follow_mode = value ? Follow::Mode::BEHIND : Follow::Mode::LOOK;
			if (placed && placed->follow.mode != Follow::Mode::OFF) {
				placed->Restart();
				placed->follow.mode = follow_mode;
				follower.Reset();
			}
			return "";
		}

		// "models/zombie.mdl" is "zombie".
		static std::string ModelText(const std::string& model)
		{
			const auto start = model.rfind('/') + 1, end = model.rfind(".mdl");
			return end == std::string::npos ? model : model.substr(start, end - start);
		}

		static Row StopRow(const char* name, bxt_cvar* cvar)
		{
			const int value = static_cast<int>(Number(cvar, FollowSettings::KEEP, FollowSettings::RETURN));
			return { name, cvar, 0, 0, 1, { "Keeps following", "Stays there", "Goes back" }, value, [cvar](int value) {
				SetNumber(cvar, static_cast<float>(value));
				UpdateSettings();
				return std::string();
			} };
		}

		static std::vector<Row> Rows(MenuPage page)
		{
			if (page == MenuPage::DEMOS)
				return DemoRows();
			if (page == MenuPage::OPTIONS) {
				const bool moved = !Text(cvars.menu_position).empty();
				const std::vector<std::string> corners = { "topleft", "topright", "bottomleft", "bottomright" };
				const auto corner = std::find(corners.begin(), corners.end(), LowerText(cvars.position));
				return {
					Switch("Show the picture", cvars.show),
					{ "Picture size", cvars.size, 0.05f, 1, 0.05f },
					{ "Picture position", cvars.position, 0, 0, 1, corners, corner == corners.end() ? 0 : static_cast<int>(corner - corners.begin()),
						[corners](int value) {
							api->cvar_set(plugin, cvars.position, corners[value].c_str());
							return std::string();
						} },
					Switch("Show yourself", cvars.player),
					{ "Flying speed", cvars.speed, MIN_SPEED, 10, 0.1f },
					{ "Glide seconds", cvars.select_time, 0, 10, 0.25f },
					{ "Default distance", cvars.default_distance, 0, 1000, 5 },
					{ "Default height", cvars.default_height, -200, 400, 5 },
					{ "Default smoothness", cvars.default_smooth, 0, 2, 0.05f },
					{ "Default steadiness", cvars.default_steady, 0, 1, 0.1f },
					Switch("Default up, down", cvars.default_level, "Moves and turns", "Stays level"),
					Switch("Default start", cvars.default_wait, "Right away", "When it sees it"),
					StopRow("Default out of view", cvars.default_stop),
					{ "Default seconds", cvars.default_stop_time, 0, 10, 0.25f },
					{ "Menu position", nullptr, 0, 0, 1, { "Automatic", "Yours" }, moved, [](int value) {
						api->cvar_set(plugin, cvars.menu_position, "");
						return std::string(value ? "Drag the title of the menu to move it." : "");
					} },
				};
			}

			const auto placed = ::Selected();
			if (!placed)
				return {};
			const auto& follow = placed->follow;
			const bool follows = follow.mode != Follow::Mode::OFF;
			// A camera shouldn't move away only because another one did.
			if (follows || std::exchange(follow_camera, placed->id) != placed->id)
				follow_mode = follows ? follow.mode : Follow::Mode::LOOK;
			follow_camera = placed->id;

			std::vector<std::string> targets = { "Nothing", "You" };
			Target target;
			const int entity = follow.entity ? follow.entity : FindAimed(Aim(*placed));
			if (follow.entity)
				targets.push_back("Entity " + std::to_string(entity) + ", " + ModelText(follow.model));
			else if (entity && game->FindTarget(entity, target))
				targets.push_back("Entity " + std::to_string(entity) + ", " + ModelText(target.model));
			return {
				{ "Field of view", cvars.fov, MIN_FOV, MAX_FOV, 1 },
				{ "Position", nullptr, 0, 0, 1, { "Free", "Locked" }, placed->locked, [](int) { return RunCommand(LockCommand); } },
				{ "Follows", nullptr, 0, 0, 1, targets, !follows ? 0 : follow.entity ? 2 : 1, SetFollow },
				{ "How", nullptr, 0, 0, 1, { "Looks at it", "Moves behind it" }, follow_mode == Follow::Mode::BEHIND, SetFollowMode },
				{ "Distance", cvars.follow_distance, 0, 1000, 5 },
				{ "Height", cvars.follow_height, -200, 400, 5 },
				{ "Smoothness", cvars.follow_smooth, 0, 2, 0.05f },
				{ "Steady in jumps", cvars.follow_steady, 0, 1, 0.1f },
				Switch("Up and down", cvars.follow_level, "Moves and turns", "Stays level"),
				Switch("Starts", cvars.follow_wait, "Right away", "When it sees it"),
				StopRow("Out of view", cvars.follow_stop),
				{ "Seconds until then", cvars.follow_stop_time, 0, 10, 0.25f },
			};
		}

		// Also chosen while the camera doesn't follow anything.
		static Follow::Mode follow_mode;
		static int follow_camera;
	};
	Follow::Mode GameMenuActions::follow_mode = Follow::Mode::LOOK;
	int GameMenuActions::follow_camera = 0;

	GameMenuActions menu_actions;
	Menu menu(menu_actions);
	Area picture; // Of the camera in this frame, or empty.
	int menu_frames = 0; // Since the menu was drawn.

	bool MenuOpen()
	{
		return menu.IsOpen();
	}

	void CloseMenu()
	{
		menu.Close();
	}

	// The game turned something that looked straight ahead, and the pointer moves by as much as the mouse did for that.
	void MoveMenuPointer(cl_enginefunc_t& client, const Vec3& turned)
	{
		const auto setting = [&](const char* name) { return client.pfnGetCvarFloat(const_cast<char*>(name)); };
		const float x = setting("m_yaw") * setting("sensitivity"), y = setting("m_pitch") * setting("sensitivity");
		const float speed = Number(cvars.menu_speed, 0.05f, 20);
		if (x != 0 && y != 0)
			menu.MoveMouse(-std::remainder(turned.y, 360.0f) / x * speed, turned.x / y * speed);
	}

	namespace menu_keys
	{
		bool ConsoleOpen()
		{
			const auto client = game->Client();
			return client && client->Con_IsVisible();
		}

		void Give(int key, bool closes)
		{
			if (closes && !menu.Typing())
				menu.Close();
			else
				menu.KeyDown(key, shift);
		}

		void Release(int key)
		{
			menu.KeyUp(key);
		}
	}

	void BXT_CALL MenuCommand(bxt_plugin*, int, const char* const*, void*)
	{
		if (menu.IsOpen()) {
			menu.Close();
			return;
		}
		if (LoadedMap().empty())
			return;
		const bool console = menu_keys::ConsoleOpen();
		if (console)
			Print("Close the console to use the menu. To open it with a key: bind F8 bxt_camera_menu");
		// The same key also closes it.
		menu_keys::opened_with = !console && Now() - menu_keys::last_time < menu_keys::SAME_MOMENT ? menu_keys::last : 0;
		control::mouse_started = false;
		menu_frames = 0;
		UpdateSettings();
		menu.Open();
	}

	struct GameCanvas : Canvas
	{
		explicit GameCanvas(const bxt_screen& screen)
		{
			width = screen.width;
			height = screen.height;
			line = std::max(screen.line_height, 8);
		}

		void Fill(const Area& area, const Color& color) override
		{
			FillRectangle(area, color);
		}

		void Text(int x, int y, const std::string& text, const Color& color) override
		{
			if (!text.empty())
				api->draw_text(plugin, x, y, text.c_str(), &color.r);
		}

		int TextWidth(const std::string& text) override
		{
			int length = 0, height = 0;
			if (const auto client = game->Client())
				client->pfnDrawConsoleStringLen(text.c_str(), &length, &height);
			return length;
		}
	};

	void DrawView(const bxt_screen& screen)
	{
		if (playback.Moving() || playback.Paused())
			api->draw_text(plugin, MARGIN, screen.height - 2 * MARGIN - screen.line_height,
				playback.Moving() ? "Moving in the demo" : "The demo is paused", nullptr);
		const bool show = Enabled(cvars.show);
		UpdateSettings();
		const auto placed = show || recording->Active() ? Selected() : nullptr;
		if ((!show || !placed) && !playback.Moving())
			StopControl();
		if (!placed) {
			view->Set(nullptr);
			view_seconds = 0;
			shown.reset();
			glide.Stop();
			if (recording->Active())
				api->draw_text(plugin, MARGIN, MARGIN, "Recording waits, there's no camera on this map", nullptr);
			return;
		}

		// Then the keys and the mouse don't do anything.
		if (placed->follow.mode == Follow::Mode::BEHIND)
			StopControl();

		CameraView settings;
		settings.corner = show;
		// MoveCamera() changes these before they are drawn, but the server already needs to know what's near the camera.
		if (!shown)
			shown = Glide::View{ placed->place, placed->fov };
		if (placed->follow.mode != Follow::Mode::OFF)
			settings.target = placed->follow.entity;
		settings.origin = shown->place.origin;
		settings.angles = shown->place.angles;

		const float scale = Number(cvars.size, 0.05f, 1);
		settings.width = static_cast<int>(screen.width * scale);
		settings.height = static_cast<int>(screen.height * scale);
		// A big picture has no room for the margin.
		settings.x = std::min(MARGIN, screen.width - settings.width);
		settings.y = std::min(MARGIN, screen.height - settings.height);
		const auto corner = LowerText(cvars.position);
		if (corner.find("right") != std::string::npos)
			settings.x = screen.width - settings.width - settings.x;
		if (corner.find("bottom") != std::string::npos)
			settings.y = screen.height - settings.height - settings.y;

		if (whole_screen) {
			settings.x = settings.y = 0;
			settings.width = screen.width;
			settings.height = screen.height;
		}

		settings.fov = shown->fov;
		settings.player = Enabled(cvars.player);
		settings.far_entities = Enabled(cvars.far_entities);
		settings.far_effects = Enabled(cvars.far_effects);
		view->Set(&settings);
		if (show)
			picture = { settings.x, settings.y, settings.width, settings.height };

		int y = show ? settings.y + 5 : MARGIN;
		const auto write = [&](const std::string& line) {
			api->draw_text(plugin, show ? settings.x + 5 : MARGIN, y, line.c_str(), nullptr);
			y += screen.line_height;
		};
		if (control::enabled)
			write("Controlling the camera");
		if (recording->Active())
			write("Recording " + Time(recording->Seconds()));
		if (Now() - selected_at < NAME_SECONDS && cameras[Map()].All().size() > 1)
			write("Camera: " + placed->name);
	}

	void BXT_CALL Hud(bxt_plugin*, const char*, void*)
	{
		bxt_screen screen;
		api->screen(plugin, &screen);
		picture = {};
		DrawView(screen);
		menu_frames = 0;
		if (!menu.IsOpen())
			return;
		GameCanvas canvas(screen);
		menu.Draw(canvas, picture.width > 0 ? &picture : nullptr);
	}

	// The folder of the plugin.
	std::filesystem::path Folder()
	{
		#ifdef _WIN32
		HMODULE module = nullptr;
		GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
			reinterpret_cast<LPCWSTR>(&Folder), &module);
		std::wstring path(32768, L'\0');
		path.resize(GetModuleFileNameW(module, &path[0], static_cast<DWORD>(path.size())));
		return std::filesystem::path(path).parent_path();
		#else
		Dl_info info = {};
		dladdr(reinterpret_cast<void*>(&Folder), &info);
		return std::filesystem::path(info.dli_fname ? info.dli_fname : "").parent_path();
		#endif
	}

	void BXT_CALL Frame(bxt_plugin*, const char*, void*)
	{
		// For when the plugin is loaded in the middle of the game.
		HookClient();
		// Without a HUD, for example in the main menu, it can't have the keys.
		// Demos also have none while they load the next level, but then it stays.
		if (menu.IsOpen() && !game->PlayingDemo() && !playback.Moving() && ++menu_frames > 30)
			menu.Close();
		const bool demo_everything = Enabled(cvars.demo_everything);
		view->SetDemoEverything(demo_everything);
		if (demo_everything)
			server::HookMessages();
		if (demo_everything || Enabled(cvars.record_sound))
			server::HookSounds();
		if (Enabled(cvars.record_sound))
			events::Hook();
		demo_sounds::Update();
		TellDescription();
		if (recording->Failed())
			StopRecording();
	}

	// Before the entities of the new map start their sounds.
	void BXT_CALL MapLoaded(bxt_plugin*, const char*, void*)
	{
		mixer->Reset();
		demo_sounds::started = false;
		if (Enabled(cvars.record_sound) || Enabled(cvars.demo_everything))
			server::HookSounds();
	}

	void BXT_CALL Unload(bxt_plugin*, const char*, void*)
	{
		StopRecording();
		control::enabled = false;
		player_params::current = nullptr;
		whole_screen = false;
		control::mouse = control::Mouse::UNKNOWN;
		control::held.clear();
		demo::ever_got_key = false;
		if (demo::changed && demo::behind > 0)
			*demo::clock += demo::behind;
		demo::changed = false;
		demo::behind = 0;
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

	recording = std::make_unique<Recording>([](const std::filesystem::path& path, const VideoFormat& format, std::string& error) {
		return MakeProcessEncoder(folder / "video-encoder.exe", path, format, error);
	});
	game = std::make_unique<BxtGame>(api, plugin, *recording);
	view = std::make_unique<Camera>(*game);
	mixer = std::make_unique<Mixer>(*game);
	folder = Folder();
	saved = std::make_unique<SavedCameras>(folder / "cameras.txt");

	const auto cvar = [](bxt_cvar*& out, const char* name, const char* value) {
		out = api->cvar(plugin, name, value);
		return out != nullptr;
	};
	if (!cvar(cvars.show, "bxt_camera", "1")
		|| !cvar(cvars.size, "bxt_camera_size", "0.3")
		|| !cvar(cvars.position, "bxt_camera_position", "topleft")
		|| !cvar(cvars.fov, "bxt_camera_fov", "90")
		|| !cvar(cvars.fov_step, "bxt_camera_fov_step", "5")
		|| !cvar(cvars.player, "bxt_camera_player", "1")
		|| !cvar(cvars.far_entities, "bxt_camera_far_entities", "1")
		|| !cvar(cvars.far_effects, "bxt_camera_far_effects", "1")
		|| !cvar(cvars.demo_everything, "bxt_camera_demo_everything", "0")
		|| !cvar(cvars.speed, "bxt_camera_speed", "1")
		|| !cvar(cvars.select_time, "bxt_camera_select_time", "0")
		|| !cvar(cvars.follow_distance, "bxt_camera_follow_distance", "150")
		|| !cvar(cvars.follow_height, "bxt_camera_follow_height", "40")
		|| !cvar(cvars.follow_smooth, "bxt_camera_follow_smooth", "0.2")
		|| !cvar(cvars.follow_steady, "bxt_camera_follow_steady", "0")
		|| !cvar(cvars.follow_level, "bxt_camera_follow_level", "0")
		|| !cvar(cvars.follow_wait, "bxt_camera_follow_wait", "0")
		|| !cvar(cvars.follow_stop, "bxt_camera_follow_stop", "0")
		|| !cvar(cvars.follow_stop_time, "bxt_camera_follow_stop_time", "1")
		|| !cvar(cvars.default_distance, "bxt_camera_default_distance", "150")
		|| !cvar(cvars.default_height, "bxt_camera_default_height", "40")
		|| !cvar(cvars.default_smooth, "bxt_camera_default_smooth", "0.2")
		|| !cvar(cvars.default_steady, "bxt_camera_default_steady", "0")
		|| !cvar(cvars.default_level, "bxt_camera_default_level", "0")
		|| !cvar(cvars.default_wait, "bxt_camera_default_wait", "0")
		|| !cvar(cvars.default_stop, "bxt_camera_default_stop", "0")
		|| !cvar(cvars.default_stop_time, "bxt_camera_default_stop_time", "1")
		|| !cvar(cvars.menu_speed, "bxt_camera_menu_speed", "1")
		|| !cvar(cvars.menu_keys, "bxt_camera_menu_keys", "")
		|| !cvar(cvars.menu_position, "bxt_camera_menu_position", "")
		|| !cvar(cvars.record_fps, "bxt_camera_record_fps", "60")
		|| !cvar(cvars.record_bitrate, "bxt_camera_record_bitrate", "20")
		|| !cvar(cvars.record_sound, "bxt_camera_record_sound", "1")
		|| !cvar(cvars.record_encoder, "bxt_camera_record_encoder", "auto")
		|| !cvar(cvars.record_codec, "bxt_camera_record_codec", "h264")
		|| !cvar(cvars.record_quality, "bxt_camera_record_quality", "0")
		|| !cvar(cvars.record_height, "bxt_camera_record_height", "0")
		|| !api->command(plugin, "bxt_camera_place", PlaceCommand, nullptr)
		|| !api->command(plugin, "bxt_camera_set", SetCommand, nullptr)
		|| !api->command(plugin, "bxt_camera_remove", RemoveCommand, nullptr)
		|| !api->command(plugin, "bxt_camera_add", AddCommand, nullptr)
		|| !api->command(plugin, "bxt_camera_select", SelectCommand, nullptr)
		|| !api->command(plugin, "bxt_camera_next", NextCommand, nullptr)
		|| !api->command(plugin, "bxt_camera_previous", PreviousCommand, nullptr)
		|| !api->command(plugin, "bxt_camera_lock", LockCommand, nullptr)
		|| !api->command(plugin, "bxt_camera_rename", RenameCommand, nullptr)
		|| !api->command(plugin, "bxt_camera_menu", MenuCommand, nullptr)
		|| !api->command(plugin, "bxt_camera_list", ListCommand, nullptr)
		|| !api->command(plugin, "bxt_camera_follow", FollowCommand, nullptr)
		|| !api->command(plugin, "bxt_camera_speed_up", SpeedUpCommand, nullptr)
		|| !api->command(plugin, "bxt_camera_speed_down", SpeedDownCommand, nullptr)
		|| !api->command(plugin, "bxt_camera_status", StatusCommand, nullptr)
		|| !api->command(plugin, "bxt_camera_switch", SwitchCommand, nullptr)
		|| !api->command(plugin, "bxt_camera_zoom_in", ZoomInCommand, nullptr)
		|| !api->command(plugin, "bxt_camera_zoom_out", ZoomOutCommand, nullptr)
		|| !api->command(plugin, "bxt_camera_control", ControlCommand, nullptr)
		|| !api->command(plugin, "bxt_camera_demo_pause", DemoPauseCommand, nullptr)
		|| !api->command(plugin, "bxt_camera_demo_record", DemoRecordCommand, nullptr)
		|| !api->command(plugin, "bxt_camera_demo_forward", DemoForwardCommand, nullptr)
		|| !api->command(plugin, "bxt_camera_demo_back", DemoBackCommand, nullptr)
		|| !api->command(plugin, "bxt_camera_save", SaveCommand, nullptr)
		|| !api->command(plugin, "bxt_camera_load", LoadCommand, nullptr)
		|| !api->command(plugin, "bxt_camera_save_all", SaveAllCommand, nullptr)
		|| !api->command(plugin, "bxt_camera_load_all", LoadAllCommand, nullptr)
		|| !api->command(plugin, "bxt_camera_record", RecordCommand, nullptr))
		return 0;

	for (const auto& function : functions)
		if (!api->hook_bxt(plugin, function.name, function.detour, function.next)) {
			Print(std::string("This version of Bunnymod XT doesn't have ") + function.name + ", which the camera needs.");
			return 0;
		}

	api->on(plugin, BXT_EVENT_HUD, Hud, nullptr);
	api->on(plugin, BXT_EVENT_MAP, MapLoaded, nullptr);
	api->on(plugin, BXT_EVENT_FRAME, Frame, nullptr);
	api->on(plugin, BXT_EVENT_UNLOAD, Unload, nullptr);
	return 1;
}
