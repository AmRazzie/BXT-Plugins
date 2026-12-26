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
#include <fstream>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "game.hpp"
#include "mouse.hpp"
#include "playback.hpp"
#include "recording.hpp"
#include "saved.hpp"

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
	bool whole_screen = false; // The camera's view replaces the player's one.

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
		bxt_cvar* record_fps;
		bxt_cvar* record_bitrate;
		bxt_cvar* record_sound;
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
		std::map<int, std::string> held; // The keys and their commands.
	}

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
	int (__cdecl* next_Host_FilterTime)(float);
	void (__cdecl* next_Cbuf_Execute)();
	void (__cdecl* next_Cbuf_AddText)(const char*);
	void (__cdecl* next_Key_Event)(int, int);
	int (__cdecl* next_HUD_Key_Event)(int, int, const char*);
	void (__cdecl* next_SCR_UpdateScreen)();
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

	bool Enabled(bxt_cvar* cvar)
	{
		return api->cvar_float(plugin, cvar) != 0;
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

	// Writes what the engine does in some frames of a demo into a file, for finding out how a version of it draws views.
	namespace debug
	{
		constexpr int FRAMES = 40;
		int frames = 0;
		std::string text;
		std::vector<uintptr_t> functions; // The start of the ones that are running.
		std::vector<uintptr_t> calls; // Where the engine's functions continue after the ones that are running.

		template <typename... T>
		void Line(const char* format, T... values)
		{
			if (!frames)
				return;
			char line[512] = "";
			if constexpr (sizeof...(values) > 0)
				std::snprintf(line, sizeof(line), format, values...);
			else
				std::snprintf(line, sizeof(line), "%s", format);
			const auto playing = static_cast<int*>(api->get_interface(plugin, "engine:demoplayback"));
			float angles[3] = {};
			if (const auto client = game->Client())
				client->GetViewAngles(angles);
			char state[96];
			std::snprintf(state, sizeof(state), "  [demo %d, angles %.3f %.3f]\n", playing ? *playing : -1, angles[0], angles[1]);
			text += line;
			text += state;
		}

		void Params(const char* name, const ref_params_t& p)
		{
			Line("%s %p: next %d, only client %d, simorg %.2f %.2f, cl_viewangles %.3f %.3f, vieworg %.2f %.2f, viewangles %.3f %.3f"
				", viewport %d %d %d %d, paused %d", name, static_cast<const void*>(&p), p.nextView, p.onlyClientDraw, p.simorg[0], p.simorg[1],
				p.cl_viewangles[0], p.cl_viewangles[1], p.vieworg[0], p.vieworg[1], p.viewangles[0], p.viewangles[1],
				p.viewport[0], p.viewport[1], p.viewport[2], p.viewport[3], p.paused);
		}

		// From V_CalcRefdef() up to SCR_UpdateScreen().
		void Stack(const uintptr_t* stack, const uintptr_t* end)
		{
			if (!frames || !calls.empty() || !end)
				return;
			static const EngineCode screen("engine:SCR_UpdateScreen");
			char line[192];
			std::snprintf(line, sizeof(line), "Engine: %p, size: %zx, SCR_UpdateScreen: %p, demoplayback: %p\nStack:\n", reinterpret_cast<void*>(screen.engine),
				screen.engine_size, reinterpret_cast<void*>(screen.rest), api->get_interface(plugin, "engine:demoplayback"));
			text += line;
			for (; stack < end; ++stack) {
				unsigned char call[7];
				if (!screen.Contains(*stack)
					|| !api->read_memory(plugin, reinterpret_cast<void*>(*stack - sizeof(call)), call, sizeof(call)))
					continue;
				// Calls of an address, a variable, and a register.
				if (call[2] != 0xE8 && call[1] != 0xFF && call[5] != 0xFF)
					continue;
				calls.push_back(*stack);
				int32_t distance = 0;
				std::memcpy(&distance, call + 3, sizeof(distance));
				const auto target = call[2] == 0xE8 && screen.Contains(*stack + distance) ? *stack + distance : 0;
				if (target)
					functions.push_back(target);
				std::snprintf(line, sizeof(line), "%p: %p, called %p\n", static_cast<const void*>(stack), reinterpret_cast<void*>(*stack),
					reinterpret_cast<void*>(target));
				text += line;
			}
		}

		// The engine's code around the calls.
		void Code()
		{
			constexpr uintptr_t PART = 0x1000;
			static const EngineCode screen("engine:SCR_UpdateScreen");
			std::set<uintptr_t> parts;
			for (const auto call : calls) {
				for (const auto address : { call - PART, call, call + PART })
					parts.insert(address / PART * PART);
			}
			for (const auto function : functions) {
				for (const auto address : { function, function + PART })
					parts.insert(address / PART * PART);
			}
			for (const auto part : parts) {
				const auto code = EngineCode::Read(part, PART);
				if (!screen.Contains(part) || code.size() != PART)
					continue;
				for (size_t i = 0; i < PART; ++i) {
					char byte[24];
					if (i % 32 == 0) {
						std::snprintf(byte, sizeof(byte), "\n%08x ", static_cast<unsigned>(part + i));
						text += byte;
					}
					std::snprintf(byte, sizeof(byte), "%02x", code[i]);
					text += byte;
				}
			}
			text += '\n';
		}

		void EndFrame()
		{
			if (!frames || --frames)
				return;
			Code();
			const auto path = folder / "debug.txt";
			std::ofstream file(path);
			file << text;
			file.close();
			Print(file ? "Wrote " + path.string() : "Can't write " + path.string());
			text.clear();
		}
	}

	// Some versions of the engine only draw one view while a demo plays, and ignore that the camera wants another one. Then
	// this calls the engine's V_RenderView() again for every view. The engine still knows about the demo there, so the
	// player's view stays right. If that isn't possible, this hides the demo from the engine after the player's view, so
	// that it asks for the next views.
	namespace demo_views
	{
		enum class Method { NORMAL, SECOND_CALL, AFTER_PLAYER, NONE };
		Method method = Method::NORMAL;
		constexpr int ENOUGH_FRAMES = 5;
		void (__cdecl* original)() = nullptr;
		uintptr_t render_view = 0;
		bool in_second_call = false;
		bool tried = false;
		ref_params_t player_params = {};
		int ignored = 0;
		int hidden_value = 0;
		const uintptr_t* stack_end = nullptr;

		// Without a demo, the engine makes the parameters from what the player does now. The next frame of the demo can still
		// need the ones from the demo, so this keeps them until all views are done, if they aren't only on the stack.
		void Hide()
		{
			const auto playing = static_cast<int*>(api->get_interface(plugin, "engine:demoplayback"));
			if (game->hides_demo || !playing || !*playing)
				return;
			debug::Line("Hide");
			hidden_value = *playing;
			*playing = 0;
			game->hides_demo = true;
			if (engine_params)
				player_params = *engine_params;
		}

		void Show()
		{
			if (!game->hides_demo)
				return;
			game->hides_demo = false;
			if (const auto playing = static_cast<int*>(api->get_interface(plugin, "engine:demoplayback")))
				*playing = hidden_value;
			debug::Line("Show");
			if (engine_params) {
				*engine_params = player_params;
				engine_params->nextView = engine_params->onlyClientDraw = 0;
			}
		}

		// The engine's parameters can be kept only if they aren't on the stack.
		void FindParams(ref_params_t* params, const uintptr_t* stack)
		{
			const auto address = reinterpret_cast<uintptr_t>(params);
			if (!engine_params && stack_end
				&& (address < reinterpret_cast<uintptr_t>(stack) || address >= reinterpret_cast<uintptr_t>(stack_end)))
				engine_params = params;
		}

		// Bunnymod XT doesn't know V_RenderView(), but SCR_UpdateScreen() calls it, and it calls V_CalcRefdef(). So while
		// that runs, the stack has the place in SCR_UpdateScreen() after the call.
		void Find(const uintptr_t* stack)
		{
			if (render_view || !stack_end)
				return;
			static const EngineCode screen("engine:SCR_UpdateScreen");
			if (!screen.rest)
				return;
			constexpr size_t LONGEST = 0x800;
			for (const auto* at = stack; at < stack_end; ++at) {
				unsigned char call[5];
				if (*at < screen.rest || *at >= screen.rest + LONGEST
					|| !api->read_memory(plugin, reinterpret_cast<void*>(*at - 5), call, 5) || call[0] != 0xE8)
					continue;
				int32_t distance;
				std::memcpy(&distance, call + 1, 4);
				// The last one is the first call.
				if (screen.Contains(*at + distance))
					render_view = *at + distance;
			}
		}

		void __cdecl V_RenderView()
		{
			debug::Line("V_RenderView");
			original();
			debug::Line("V_RenderView end");
			if (method != Method::SECOND_CALL || !game->PlayingDemo() || !view->WasIgnored())
				return;
			// The camera's view, and after it the one that restores the player's view. Usually each one needs a call.
			in_second_call = true;
			for (int i = 0; i < 2 && !view->Finished(); ++i) {
				debug::Line("Second call");
				original();
			}
			in_second_call = false;
		}

		// The engine doesn't keep that there should be another view.
		void BeginView(ref_params_t& params)
		{
			if (in_second_call && !view->Finished())
				params.nextView = 1;
		}

		// Between two frames.
		void Update()
		{
			if (method == Method::SECOND_CALL && render_view && !tried) {
				tried = true;
				if (!api->hook(plugin, reinterpret_cast<void*>(render_view), reinterpret_cast<void*>(V_RenderView),
					reinterpret_cast<void**>(&original)))
					original = nullptr;
			}
			if (!game->PlayingDemo() || !view->WasIgnored()) {
				ignored = 0;
				// The next demo can try again.
				if (method == Method::NONE && !game->PlayingDemo()) {
					method = Method::NORMAL;
					tried = original != nullptr;
				}
			} else if (method != Method::NONE && ++ignored > ENOUGH_FRAMES) {
				ignored = 0;
				method = static_cast<Method>(static_cast<int>(method) + 1);
				if (method == Method::NONE)
					Print("This game doesn't draw the camera while a demo plays. bxt_camera_status shows more about it.");
			}
		}
	}

	void __cdecl SCR_UpdateScreen()
	{
		uintptr_t here = 0;
		const auto old = std::exchange(demo_views::stack_end, &here);
		debug::Line("SCR_UpdateScreen");
		next_SCR_UpdateScreen();
		debug::Line("SCR_UpdateScreen end");
		demo_views::stack_end = old;
		demo_views::Show();
	}

	void __cdecl V_CalcRefdef(ref_params_t* params)
	{
		debug::Params("V_CalcRefdef", *params);
		demo_views::BeginView(*params);
		if (view->BeginView(*params, ThirdPerson())) {
			debug::Params("Camera", *params);
			return;
		}

		uintptr_t here = 0;
		demo_views::Find(&here);
		debug::Stack(&here, demo_views::stack_end);
		demo_views::FindParams(params, &here);
		next_V_CalcRefdef(params);
		player_view = {
			{ params->vieworg[0], params->vieworg[1], params->vieworg[2] },
			{ params->viewangles[0], params->viewangles[1], params->viewangles[2] },
		};

		// Asks the engine for the view of the camera after this one.
		view->EndPlayerView(*params);
		debug::Params("Player", *params);
	}

	void __cdecl HUD_VidInit()
	{
		view->ForgetEntities();
		if (game->PlayingDemo()) {
			mixer->Reset();
			playback.NewLevel();
		} else {
			mixer->Restart();
			// A new map or a loaded save, where the player has to be able to move.
			control::enabled = false;
		}
		next_HUD_VidInit();
	}

	void EndViews()
	{
		demo_views::Show();
		view->EndFrame();
		view->NewFrame();
		// A demo that is recorded gets this with every packet, and would play without the player's view.
		if (engine_params)
			engine_params->onlyClientDraw = 0;
	}

	void __cdecl HUD_Redraw(float time, int intermission)
	{
		debug::Line("HUD_Redraw");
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
		debug::EndFrame();
		debug::Line("HUD_Frame, method %d", static_cast<int>(demo_views::method));
		demo_views::Update();
		control::Demo();
		next_HUD_Frame(time);
	}

	void __cdecl HUD_DrawTransparentTriangles()
	{
		debug::Line("HUD_DrawTransparentTriangles");
		if (view->DrawingPlayer()) {
			next_HUD_DrawTransparentTriangles();
			// The player's view is done after this.
			if (demo_views::method == demo_views::Method::AFTER_PLAYER && game->PlayingDemo() && view->WasIgnored())
				demo_views::Hide();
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

	// Moving the camera instead of the player.
	namespace control
	{
		void (__cdecl* original)(float, usercmd_t*, int);
		unsigned short player_buttons = 0;
		bool mouse_started = false;
		StillPointer still;

		void Move(Placed& placed, const usercmd_t& cmd, float frame_time)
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
			const float time = std::min(std::max(frame_time, 0.0f), 0.1f);
			placed.origin.x += (forward[0] * cmd.forwardmove + right[0] * cmd.sidemove) * time;
			placed.origin.y += (forward[1] * cmd.forwardmove + right[1] * cmd.sidemove) * time;
			placed.origin.z += (forward[2] * cmd.forwardmove + right[2] * cmd.sidemove + vertical) * time;
		}

		void Fly(cl_enginefunc_t& client, Placed& placed, float frame_time, usercmd_t* cmd)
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
			Move(placed, *cmd, frame_time);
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

		// The engine doesn't ask for the player's keys while a demo plays, so this does. It uses the real time, because
		// the demo can be paused.
		void Demo()
		{
			static double last = 0;
			const double now = Now();
			const auto frame_time = static_cast<float>(std::min(now - last, 0.1));
			last = now;
			const auto client = game->Client();
			if (!enabled || !original || !client || !game->PlayingDemo())
				return;
			const auto placed = cameras.find(Map());
			if (placed == cameras.end())
				return;
			// The demo also has the keys of the player who recorded it, so the game's own movement isn't used.
			auto keys = Keys();
			auto& angles = placed->second.angles;
			const auto old = placed->second;
			usercmd_t unused = {};
			Fly(*client, placed->second, 0, &unused);
			placed->second.origin = old.origin;
			const bool turned = angles.x != old.angles.x || angles.y != old.angles.y;
			Move(placed->second, keys, frame_time);

			// Some versions of the game don't use the mouse in demos.
			int x = 0, y = 0;
			if (turned && mouse == Mouse::UNKNOWN)
				mouse = Mouse::GAME;
			if (mouse == Mouse::GAME || !in_game
				|| !MovePointer(client->GetWindowCenterX(), client->GetWindowCenterY(), x, y)) {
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
			const auto setting = [&](const char* name) { return client->pfnGetCvarFloat(const_cast<char*>(name)); };
			const float speed = setting("sensitivity");
			angles.y -= setting("m_yaw") * speed * x;
			angles.y -= 360 * std::floor((angles.y + 180) / 360);
			angles.x = std::min(std::max(angles.x + setting("m_pitch") * speed * y, -89.0f), 89.0f);
		}

		void __cdecl CL_CreateMove(float frame_time, usercmd_t* cmd, int active)
		{
			debug::Line("CL_CreateMove %f, active %d", frame_time, active);
			const auto client = game->Client();
			const auto placed = enabled && active && client ? cameras.find(Map()) : cameras.end();
			if (placed == cameras.end() || game->PlayingDemo()) {
				original(frame_time, cmd, active);
				if (!enabled)
					player_buttons = cmd->buttons;
				return;
			}

			float player[3];
			client->GetViewAngles(player);
			Fly(*client, placed->second, frame_time, cmd);

			// The player stands still, and keeps ducking if they did before.
			for (int i = 0; i < 3; ++i)
				cmd->viewangles[i] = player[i];
			cmd->forwardmove = cmd->sidemove = cmd->upmove = 0;
			cmd->buttons = player_buttons & IN_DUCK;
			cmd->impulse = 0;
			cmd->weaponselect = 0;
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
				const auto end = command.find_first_of(" \t\";\r\n", start);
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
		FUNCTION("engine", SCR_UpdateScreen, nullptr),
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

	// Also replaces values that aren't numbers.
	float Number(bxt_cvar* cvar, float min, float max)
	{
		const float value = api->cvar_float(plugin, cvar);
		return value != value ? min : std::min(std::max(value, min), max);
	}

	std::string LoadedMap()
	{
		const auto map = Map();
		if (map.empty())
			Print("Load a map first.");
		return map;
	}

	Placed* FindCamera()
	{
		const auto map = LoadedMap();
		const auto placed = cameras.find(map);
		if (placed != cameras.end())
			return &placed->second;
		if (!map.empty())
			Print("There's no camera on this map. bxt_camera_place places one.");
		return nullptr;
	}

	void PrintPlace(const char* what, const Placed& placed)
	{
		char text[256];
		std::snprintf(text, sizeof(text), "%s To put it here again: bxt_camera_set %.2f %.2f %.2f %.2f %.2f", what,
			placed.origin.x, placed.origin.y, placed.origin.z, placed.angles.x, placed.angles.y);
		Print(text);
	}

	void SetFov(float fov)
	{
		char text[32];
		std::snprintf(text, sizeof(text), "%g", fov);
		api->cvar_set(plugin, cvars.fov, text);
	}

	void Place(const Placed& placed)
	{
		const auto map = LoadedMap();
		if (map.empty())
			return;
		cameras[map] = placed;
		PrintPlace("Placed the camera.", placed);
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
		Place({ { values[0], values[1], values[2] }, { values[3], values[4], 0 } });
	}

	void BXT_CALL DebugCommand(bxt_plugin*, int, const char* const*, void*)
	{
		if (!game->PlayingDemo() || !view->Active()) {
			Print("Play a demo and place a camera first.");
			return;
		}
		whole_screen = false;
		// From the first method, so that all of them are in the file.
		demo_views::method = demo_views::Method::NORMAL;
		demo_views::ignored = 0;
		debug::text = "Build " + std::to_string(api->build_number ? api->build_number(plugin) : 0) + ", "
			+ (demo_views::original ? "V_RenderView is hooked" : "V_RenderView isn't hooked") + '\n';
		debug::calls.clear();
		debug::functions.clear();
		debug::frames = debug::FRAMES;
	}

	void BXT_CALL StatusCommand(bxt_plugin*, int, const char* const*, void*)
	{
		const auto client = game->Client();
		const auto map = Map();
		Print("Game: " + std::to_string(api->build_number ? api->build_number(plugin) : 0) + ", map: " + (map.empty() ? "none" : map)
			+ ", camera on this map: " + (cameras.count(map) ? "yes" : "no")
			+ ", demo: " + (game->PlayingDemo() ? "yes" : "no") + ", spectator: " + (client && client->IsSpectateOnly() ? "yes" : "no")
			+ ", waits: " + (game->video_waits ? "yes" : "no") + ", clock: " + (demo::clock ? "yes" : "no"));
		Print(view->Status() + "\nMethod in demos: " + std::to_string(static_cast<int>(demo_views::method)) + ", V_RenderView: " + (demo_views::original ? "yes" : demo_views::render_view ? "found" : "not found")
			+ ", parameters: " + (engine_params ? "kept" : "on the stack")
			+ ", SCR_UpdateScreen: " + (HasFunction("engine:SCR_UpdateScreen") ? "yes" : "no")
			+ ", mouse: " + std::to_string(static_cast<int>(control::mouse)) + ", in the game: " + (control::in_game ? "yes" : "no")
			+ ", keys from the game: " + (demo::ever_got_key ? "yes" : "no"));
	}

	void BXT_CALL RemoveCommand(bxt_plugin*, int, const char* const*, void*)
	{
		cameras.erase(Map());
	}

	void Zoom(float direction)
	{
		const float step = Number(cvars.fov_step, 0.1f, MAX_FOV);
		const float fov = Number(cvars.fov, MIN_FOV, MAX_FOV) + direction * step;
		SetFov(std::min(std::max(fov, MIN_FOV), MAX_FOV));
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

	void StopControl()
	{
		if (!control::enabled)
			return;
		control::enabled = false;
		const auto placed = cameras.find(Map());
		if (placed != cameras.end())
			PrintPlace("You control the player again.", placed->second);
		else
			Print("You control the player again.");
	}

	void BXT_CALL ControlCommand(bxt_plugin*, int, const char* const*, void*)
	{
		if (control::enabled) {
			StopControl();
			return;
		}
		if (!FindCamera())
			return;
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

	// Names can have spaces, with or without quotes.
	std::string JoinName(int argc, const char* const* argv)
	{
		std::string name;
		for (int i = 0; i < argc; ++i)
			name += (i > 0 ? " " : "") + std::string(argv[i]);
		return name;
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
		const bool ok = saved->Save({ Map(), name, { placed->origin.x, placed->origin.y, placed->origin.z,
			placed->angles.x, placed->angles.y, Number(cvars.fov, MIN_FOV, MAX_FOV) } });
		Print(ok ? "Saved the camera \"" + name + "\" for " + Map() + "."
			: "The camera wasn't saved, because this file couldn't be written: " + saved->Path().u8string());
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
				float values[6];
				for (int i = 0; i < 6; ++i)
					values[i] = static_cast<float>(camera.values[i]);
				SetFov(std::min(std::max(values[5], MIN_FOV), MAX_FOV));
				Place({ { values[0], values[1], values[2] }, { values[3], values[4], 0 } });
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

	std::string Time(double seconds)
	{
		const int whole = static_cast<int>(seconds);
		char text[32];
		std::snprintf(text, sizeof(text), "%d:%02d", whole / 60, whole % 60);
		return text;
	}

	void StopRecording()
	{
		if (!recording->Active())
			return;
		const auto path = recording->Path().u8string();
		if (recording->Stop()) {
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
			char text[64];
			const auto now = std::time(nullptr);
			std::strftime(text, sizeof(text), "%Y-%m-%d_%H-%M-%S", std::localtime(&now));
			name = Map() + "_" + text;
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
		const int fps = static_cast<int>(Number(cvars.record_fps, 10, 240));
		recording->Start(path, fps, static_cast<int>(Number(cvars.record_bitrate, 1, 200) * 1000000),
			Enabled(cvars.record_sound) ? mixer.get() : nullptr);
		Print("Recording the camera's view. Run bxt_camera_record again to stop.");
	}

	void BXT_CALL Hud(bxt_plugin*, const char*, void*)
	{
		bxt_screen screen;
		api->screen(plugin, &screen);
		if (playback.Moving() || playback.Paused())
			api->draw_text(plugin, MARGIN, screen.height - 2 * MARGIN - screen.line_height,
				playback.Moving() ? "Moving in the demo" : "The demo is paused", nullptr);
		const bool show = Enabled(cvars.show);
		const auto placed = show || recording->Active() ? cameras.find(Map()) : cameras.end();
		if ((!show || placed == cameras.end()) && !playback.Moving())
			StopControl();
		if (placed == cameras.end()) {
			view->Set(nullptr);
			if (recording->Active())
				api->draw_text(plugin, MARGIN, MARGIN, "Recording waits, there's no camera on this map", nullptr);
			return;
		}

		CameraView settings;
		settings.corner = show;
		settings.whole_screen = show && whole_screen;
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

		settings.fov = Number(cvars.fov, MIN_FOV, MAX_FOV);
		settings.player = Enabled(cvars.player);
		settings.far_entities = Enabled(cvars.far_entities);
		settings.far_effects = Enabled(cvars.far_effects);
		view->Set(&settings);

		if (control::enabled)
			api->draw_text(plugin, settings.x + 5, settings.y + 5, "Controlling the camera", nullptr);
		if (recording->Active()) {
			const auto line = "Recording " + Time(recording->Seconds());
			const int y = show ? settings.y + 5 + (control::enabled ? screen.line_height : 0) : MARGIN;
			api->draw_text(plugin, show ? settings.x + 5 : MARGIN, y, line.c_str(), nullptr);
		}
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
		const bool demo_everything = Enabled(cvars.demo_everything);
		view->SetDemoEverything(demo_everything);
		if (demo_everything)
			server::HookMessages();
		if (demo_everything || Enabled(cvars.record_sound))
			server::HookSounds();
		if (Enabled(cvars.record_sound))
			events::Hook();
		demo_sounds::Update();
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
		demo_views::Show();
		demo_views::method = demo_views::Method::NORMAL;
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

	recording = std::make_unique<Recording>(MakeMp4Encoder);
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
		|| !cvar(cvars.record_fps, "bxt_camera_record_fps", "60")
		|| !cvar(cvars.record_bitrate, "bxt_camera_record_bitrate", "20")
		|| !cvar(cvars.record_sound, "bxt_camera_record_sound", "1")
		|| !api->command(plugin, "bxt_camera_place", PlaceCommand, nullptr)
		|| !api->command(plugin, "bxt_camera_set", SetCommand, nullptr)
		|| !api->command(plugin, "bxt_camera_remove", RemoveCommand, nullptr)
		|| !api->command(plugin, "bxt_camera_status", StatusCommand, nullptr)
		|| !api->command(plugin, "bxt_camera_switch", SwitchCommand, nullptr)
		|| !api->command(plugin, "bxt_camera_debug", DebugCommand, nullptr)
		|| !api->command(plugin, "bxt_camera_zoom_in", ZoomInCommand, nullptr)
		|| !api->command(plugin, "bxt_camera_zoom_out", ZoomOutCommand, nullptr)
		|| !api->command(plugin, "bxt_camera_control", ControlCommand, nullptr)
		|| !api->command(plugin, "bxt_camera_demo_pause", DemoPauseCommand, nullptr)
		|| !api->command(plugin, "bxt_camera_demo_forward", DemoForwardCommand, nullptr)
		|| !api->command(plugin, "bxt_camera_demo_back", DemoBackCommand, nullptr)
		|| !api->command(plugin, "bxt_camera_save", SaveCommand, nullptr)
		|| !api->command(plugin, "bxt_camera_load", LoadCommand, nullptr)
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
