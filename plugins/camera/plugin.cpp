// A camera in the level, with its view in a corner of the screen. This connects the parts with the game, see plugin.hpp.

#include "plugin.hpp"

#include "demo.hpp"
#include "game_menu.hpp"
#include "hud.hpp"
#include "keys.hpp"
#include "record.hpp"
#include "scene.hpp"
#include "undo.hpp"
#include "typing.hpp"
#include "usage.hpp"

#ifndef _WIN32
#include <dlfcn.h>
#endif

namespace camera
{
	std::filesystem::path plugin_folder;

	namespace
	{
		void (__cdecl* next_HUD_Init)();
		void (__cdecl* next_HUD_Shutdown)();
		void (__cdecl* next_HUD_VidInit)();
		void (__cdecl* next_HUD_Redraw)(float, int);
		void (__cdecl* next_HUD_Frame)(double);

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
			{ "Demo_ReadBuffer", reinterpret_cast<void*>(demo::Demo_ReadBuffer), reinterpret_cast<void**>(&demo::original_ReadBuffer), nullptr },
		};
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
				*hook.original = nullptr;
			}
			tried_client_hooks = false;
		}

		void __cdecl HUD_Init()
		{
			// The game may have a new window after this.
			StopRecording();
			UnhookClient();
			HookClient();
			next_HUD_Init();
		}

		void __cdecl HUD_Shutdown()
		{
			// When the game closes, the plugin is unloaded only after Windows has stopped all other threads, which is too late
			// for finishing a video.
			StopRecording();
			FinishSetup();
			next_HUD_Shutdown();
		}

		void __cdecl HUD_VidInit()
		{
			view->ForgetEntities();
			shown.reset();
			follower.Reset();
			ForgetMovements();
			UpdateSetup();
			for (auto& map : cameras)
				map.second.RestartAll();
			visible.clear();
			last_visible.clear();
			if (game->PlayingDemo()) {
				mixer->Reset();
				demo::NewLevel();
			} else {
				mixer->Restart();
				if (!MenuSharesKeys())
					CloseMenu();
				// A new map or a loaded save, where the player has to be able to move.
				freecam::Remove();
				control::enabled = false;
			}
			next_HUD_VidInit();
		}

		void TakeMain()
		{
			if (!recording->HasMain() || game->video_waits)
				return;
			int window[4];
			game->GetViewport(window);
			recording->TakeMain(window);
		}

		// While there's a video of the camera, the picture in the corner is a copy of it.
		void DrawCorner()
		{
			int rectangle[4];
			if (recording->HasCamera() && !game->video_waits && view->CornerRectangle(rectangle))
				recording->DrawPicture(rectangle, Camera::BORDER);
		}

		// The game draws the HUD once more, for the video of the camera.
		bool drawing_video_hud = false;
		void DrawOverlay();

		void __cdecl HUD_Redraw(float time, int intermission)
		{
			// All views are drawn.
			EndViews();
			// The camera has its own video then, so its picture isn't in the one of the main view.
			const bool both = recording->HasCamera() && recording->HasMain();
			const bool camera_hud = recording->HasCameraHud();
			if (both && !recording->HasHud())
				TakeMain();
			// With the HUD in the camera's video, the picture in the corner gets it first.
			if (!camera_hud && (!both || !recording->HasHud()))
				DrawCorner();
			if (!both && !recording->HasHud())
				TakeMain();
			{
				const HiddenHud hidden;
				next_HUD_Redraw(time, intermission);
			}
			// The labels of other plugins in the views of the cameras. They're part of the HUD.
			DrawViewLabels();
			// All plugins have drawn their HUD now.
			if (recording->HasHud())
				TakeMain();
			if (recording->WaitsForHud())
				recording->AddHud([&] {
					const HiddenHud hidden;
					const HudInVideo projection;
					drawing_video_hud = true;
					next_HUD_Redraw(time, intermission);
					drawing_video_hud = false;
				});
			if (camera_hud)
				DrawCorner();
			// Nothing of this is in videos.
			DrawOverlay();
		}

		void __cdecl HUD_Frame(double time)
		{
			// Also if there was no HUD.
			EndViews();
			CheckViews();
			UpdateCrosshair();
			control::Demo();
			auto_switch::CheckStart();
			next_HUD_Frame(time);
		}

		std::vector<Function> Functions()
		{
			std::vector<Function> all = {
				FUNCTION("client", HUD_Init, nullptr),
				FUNCTION("client", HUD_Shutdown, nullptr),
				FUNCTION("client", HUD_VidInit, nullptr),
				FUNCTION("client", HUD_Redraw, "there is no picture"),
				FUNCTION("client", HUD_Frame, nullptr),
			};
			for (const auto& part : { ViewFunctions(), KeyFunctions(), HudFunctions(), demo::PlaybackFunctions(), SoundFunctions() })
				all.insert(all.end(), part.begin(), part.end());
			return all;
		}

		void BXT_CALL StatusCommand(bxt_plugin*, int, const char* const*, void*)
		{
			const auto client = game->Client();
			const auto map = Map();
			const auto placed = Selected();
			Print("Game: " + std::to_string(api->build_number ? api->build_number(plugin) : 0) + ", map: " + (map.empty() ? "none" : map)
				+ ", camera on this map: " + (placed ? "yes, \"" + placed->name + "\" of " + std::to_string(cameras[map].All().size()) : "no")
				+ ", demo: " + (game->PlayingDemo() ? "yes" : "no") + ", spectator: " + (client && client->IsSpectateOnly() ? "yes" : "no")
				+ ", waits: " + (game->video_waits ? "yes" : "no") + ", clock: " + (demo::HasClock() ? "yes" : "no"));
			Print(view->Status() + "\nParameters: " + (engine_params ? "kept" : "on the stack")
				+ ", keys in demos: " + (control::engine_asks ? "yes" : "no")
				+ ", mouse: " + std::to_string(static_cast<int>(control::mouse)) + ", in the game: " + (control::in_game ? "yes" : "no")
				+ ", keys from the game: " + (ever_got_key ? "yes" : "no")
				+ ", ground: " + std::to_string(player_ground.value) + " of " + std::to_string(player_ground.least) + " to "
				+ std::to_string(player_ground.most) + ", feet: " + NumberText(player_feet)
				+ "\n" + CrosshairStatus() + "\nSwitching: " + auto_switch::Status() + "\nLast switches: " + auto_switch::LastSwitches()
				+ "\nSave: " + (UsedSave().empty() ? "none" : UsedSave()) + (SetupChanged() ? " with changes" : "") + ", for " + PlaceText(UsedPlace())
				+ "\nLast click: " + menu_keys::LastClick());
		}

		std::vector<Command> Commands()
		{
			std::vector<Command> all = {
				{ "bxt_camera_help", HelpCommand },
				{ "bxt_camera_guide", GuideCommand },
				{ "bxt_camera_ffmpeg", FfmpegCommand },
				{ "bxt_camera_menu", MenuCommand },
				{ "bxt_camera_path_menu", PathMenuCommand },
				{ "bxt_camera_demo_menu", DemoMenuCommand },
				{ "bxt_camera_saves_menu", SavesMenuCommand },
				{ "bxt_camera_options_menu", OptionsMenuCommand },
				{ "bxt_camera_last_menu", LastMenuCommand },
				{ "bxt_camera_hud", HudCommand },
				{ "bxt_camera_grid", GridCommand },
				{ "bxt_camera_record", RecordCommand },
				{ "bxt_camera_status", StatusCommand },
			};
			for (const auto& part : { CameraCommands(), SaveCommands(), KindCommands(), UndoCommands(), path::Commands(), demo::Commands() })
				all.insert(all.end(), part.begin(), part.end());
			return all;
		}

		bool MakeCvars()
		{
			const auto cvar = [](bxt_cvar*& out, const char* name, const char* value) {
				out = api->cvar(plugin, name, value);
				usage::AddVariable(out, name, value);
				return out != nullptr;
			};
			return cvar(cvars.show, "bxt_camera", "1")
				&& cvar(cvars.size, "bxt_camera_size", "0.25")
				&& cvar(cvars.position, "bxt_camera_position", "topleft")
				&& cvar(cvars.fov, "bxt_camera_fov", "90")
				&& cvar(cvars.fov_step, "bxt_camera_fov_step", "5")
				&& cvar(cvars.player, "bxt_camera_player", "1")
				&& cvar(cvars.far_entities, "bxt_camera_far_entities", "1")
				&& cvar(cvars.far_effects, "bxt_camera_far_effects", "1")
				&& cvar(cvars.demo_everything, "bxt_camera_demo_everything", "0")
				&& cvar(cvars.demo_seconds, "bxt_camera_demo_seconds", "5")
				&& cvar(cvars.demo_speed, "bxt_camera_demo_speed", "1")
				&& cvar(cvars.demo_sort, "bxt_camera_demo_sort", "date")
				&& cvar(cvars.demo_reset_sounds, "bxt_camera_demo_reset_sounds", "1")
				&& cvar(cvars.hide_hud, "bxt_camera_hide_hud", "0")
				&& cvar(cvars.crosshair, "bxt_camera_crosshair", "0")
				&& cvar(cvars.speed, "bxt_camera_speed", "2")
				&& cvar(cvars.drawings, "bxt_camera_plugin_drawings", "1")
				&& cvar(cvars.grid, "bxt_camera_show_grid", "0")
				&& cvar(cvars.in_grid, "bxt_camera_in_grid", "1")
				&& cvar(cvars.select_time, "bxt_camera_select_time", "1")
				&& cvar(cvars.path_start, "bxt_camera_path_start", "1")
				&& cvar(cvars.path_repeat, "bxt_camera_path_repeat", "0")
				&& cvar(cvars.path_speed, "bxt_camera_path_speed", "1")
				&& cvar(cvars.path_seconds, "bxt_camera_path_seconds", "3")
				&& cvar(cvars.cones, "bxt_camera_cones", "2")
				&& cvar(cvars.cones_long, "bxt_camera_cones_long", "1")
				&& cvar(cvars.ray, "bxt_camera_ray", "1")
				&& cvar(cvars.path_show, "bxt_camera_path_show", "1")
				&& cvar(cvars.path_show_in_picture, "bxt_camera_path_show_in_picture", "1")
				&& cvar(cvars.follow_distance, "bxt_camera_follow_distance", "150")
				&& cvar(cvars.follow_height, "bxt_camera_follow_height", "0")
				&& cvar(cvars.follow_smooth, "bxt_camera_follow_smooth", "0.2")
				&& cvar(cvars.follow_steady, "bxt_camera_follow_steady", "0")
				&& cvar(cvars.follow_level, "bxt_camera_follow_level", "0")
				&& cvar(cvars.follow_wait, "bxt_camera_follow_wait", "0")
				&& cvar(cvars.follow_stop, "bxt_camera_follow_stop", "1")
				&& cvar(cvars.follow_stop_time, "bxt_camera_follow_stop_time", "1")
				&& cvar(cvars.follow_side, "bxt_camera_follow_side", "0")
				&& cvar(cvars.follow_tilt, "bxt_camera_follow_tilt", "0")
				&& cvar(cvars.follow_keep_angle, "bxt_camera_follow_keep_angle", "0")
				&& cvar(cvars.orbit_player, "bxt_camera_orbit_player", "1")
				&& cvar(cvars.auto_on, "bxt_camera_auto", "1")
				&& cvar(cvars.auto_use, "bxt_camera_auto_use", "1")
				&& cvar(cvars.auto_when, "bxt_camera_auto_when", "0")
				&& cvar(cvars.auto_seconds, "bxt_camera_auto_seconds", "5")
				&& cvar(cvars.auto_lost, "bxt_camera_auto_lost", "1")
				&& cvar(cvars.auto_random, "bxt_camera_auto_random", "0")
				&& cvar(cvars.default_auto_when, "bxt_camera_default_auto_when", "0")
				&& cvar(cvars.default_auto_seconds, "bxt_camera_default_auto_seconds", "5")
				&& cvar(cvars.default_auto_lost, "bxt_camera_default_auto_lost", "1")
				&& cvar(cvars.default_auto_random, "bxt_camera_default_auto_random", "0")
				&& cvar(cvars.default_select_time, "bxt_camera_default_select_time", "1")
				&& cvar(cvars.default_belongs, "bxt_camera_default_belongs_to", "map")
				&& cvar(cvars.default_distance, "bxt_camera_default_distance", "150")
				&& cvar(cvars.default_height, "bxt_camera_default_height", "0")
				&& cvar(cvars.default_smooth, "bxt_camera_default_smooth", "0.2")
				&& cvar(cvars.default_steady, "bxt_camera_default_steady", "0")
				&& cvar(cvars.default_level, "bxt_camera_default_level", "0")
				&& cvar(cvars.default_wait, "bxt_camera_default_wait", "0")
				&& cvar(cvars.default_stop, "bxt_camera_default_stop", "1")
				&& cvar(cvars.default_stop_time, "bxt_camera_default_stop_time", "1")
				&& cvar(cvars.default_keep_angle, "bxt_camera_default_keep_angle", "0")
				&& cvar(cvars.menu_speed, "bxt_camera_menu_speed", "1")
				&& cvar(cvars.menu_keys, "bxt_camera_menu_keys", "")
				&& cvar(cvars.open_keys, "bxt_camera_open_keys", "")
				&& cvar(cvars.menu_simple, "bxt_camera_menu_simple", "0")
				&& cvar(cvars.game_keys, "bxt_camera_game_keys", "0")
				&& cvar(cvars.menu_position, "bxt_camera_menu_position", "")
				&& cvar(cvars.menu_transparency, "bxt_camera_menu_transparency", "10")
				&& cvar(cvars.buttons_position, "bxt_camera_buttons_position", "1 0")
				&& cvar(cvars.buttons_transparency, "bxt_camera_buttons_transparency", HasSharedMenus() ? "7" : "40")
				&& cvar(cvars.buttons_layout, "bxt_camera_buttons_layout", "1")
				&& cvar(cvars.buttons_columns, "bxt_camera_buttons_columns", "1")
				&& cvar(cvars.buttons_order, "bxt_camera_buttons_order", "")
				&& cvar(cvars.controls_position, "bxt_camera_controls_position", BESIDE)
				&& cvar(cvars.controls_columns, "bxt_camera_controls_columns", "1")
				&& cvar(cvars.demos_position, "bxt_camera_demos_position", "")
				&& cvar(cvars.menu_sizes, "bxt_camera_menu_sizes", "")
				&& cvar(cvars.last_preset, "bxt_camera_last_preset", "Free camera")
				&& cvar(cvars.own_menus, "bxt_camera_own_menus", "")
				&& cvar(cvars.guide_step, "bxt_camera_guide_step", "0")
				&& cvar(cvars.record_fps, "bxt_camera_record_fps", "100")
				&& cvar(cvars.record_bitrate, "bxt_camera_record_bitrate", "20")
				&& cvar(cvars.record_sound, "bxt_camera_record_sound", "1")
				&& cvar(cvars.record_sound_from, "bxt_camera_record_sound_from", "0")
				&& cvar(cvars.record_sound_file, "bxt_camera_record_sound_file", "0")
				&& cvar(cvars.record_view, "bxt_camera_record_view", "0")
				&& cvar(cvars.record_hud, "bxt_camera_record_hud", "0")
				&& cvar(cvars.record_ffmpeg, "bxt_camera_record_ffmpeg", "1")
				&& cvar(cvars.record_encoder, "bxt_camera_record_encoder", "auto")
				&& cvar(cvars.record_codec, "bxt_camera_record_codec", "h264")
				&& cvar(cvars.record_quality, "bxt_camera_record_quality", "80")
				&& cvar(cvars.record_height, "bxt_camera_record_height", "0");
		}

		void BXT_CALL Hud(bxt_plugin*, const char*, void*)
		{
			if (drawing_video_hud)
				return;
			bxt_screen screen;
			api->screen(plugin, &screen);
			DrawOwnCrosshairs(screen);
			// The names are part of the HUD, so videos with the HUD have them.
			if (recording->HasHud())
				DrawGridNames();
		}

		void DrawOverlay()
		{
			bxt_screen screen;
			api->screen(plugin, &screen);
			// Without the HUD, there's only what the player sees in the level.
			std::vector<std::string> info;
			if ((demo::Moving() || demo::Paused()) && (MenuOpen() || !Enabled(cvars.hide_hud) || MenuShowsHud()))
				info.push_back(demo::Moving() ? "Moving in the demo" : demo::AtEnd() ? "This is the end of the demo" : "The demo is paused");
			if (!recording->HasHud())
				DrawGridNames();
			const auto view_place = DrawView(screen, info);
			const Area picture{ view_place.x, view_place.y, view_place.width, view_place.height };
			if (pick::Active())
				info.push_back(std::string("Now ") + pick::HINT);
			else if (!click::Holds())
				DrawGridPointed();
			DrawMenu(screen, picture);
			// Below the names in the grid.
			DrawInfo(screen, picture, view->HasGrid() ? MARGIN + screen.line_height : MARGIN, std::move(info));
		}

		void BXT_CALL World(bxt_plugin*, const char*, void*)
		{
			if (view->DrawingPlayer() && MenuHasMouse())
				KeepPlayerView();
			// These are never in a video, so they aren't on the screen while it gets recorded.
			if (view->DrawingPlayer() && !recording->HasMain())
				path::Draw();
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
			HookSetCrosshair();
			HookWorldToScreen();
			UpdateSetup();
			WatchChanges();
			UpdateMenu();
			demo::UpdateRecording();
			if (Enabled(cvars.record_sound)) {
				HookServerSounds();
				HookEventSounds();
			}
			UpdateRecording();
			usage::Frame();
		}

		// Before the entities of the new map start their sounds.
		void BXT_CALL MapLoaded(bxt_plugin*, const char*, void*)
		{
			mixer->Reset();
			demo::NewMap();
			if (Enabled(cvars.record_sound) || Enabled(cvars.demo_everything))
				HookServerSounds();
		}

		void BXT_CALL Unload(bxt_plugin*, const char*, void*)
		{
			StopRecording();
			FinishSetup();
			StopTyping();
			usage::Unload();
			control::Reset();
			ShowCrosshair();
			ForgetView();
			whole_screen = false;
			ever_got_key = false;
			demo::ResetPlayback();
			view->Set(nullptr);
			view->EndFrame();
			// The engine can keep this from the last view, and then it wouldn't draw the player's view anymore.
			if (engine_params)
				engine_params->onlyClientDraw = 0;
		}
	}

	void TellMissing()
	{
		static bool told_missing = false;
		if (told_missing)
			return;
		told_missing = true;
		for (const auto& function : Functions())
			if (function.without && !HasFunction(function.name))
				Print(std::string(function.name) + " wasn't found in this game, so " + function.without + ".");
		if (!api->get_interface(plugin, "engine:scr_fov_value"))
			Print("scr_fov_value wasn't found in this game, so bxt_camera_fov doesn't work.");
		if (!effects::original)
			Print("HUD_TempEntUpdate couldn't be hooked in this game, so there are no far effects.");
	}
}

using namespace camera;

BXT_PLUGIN_EXPORT int BXT_CALL bxt_plugin_main(const bxt_api* bxt, bxt_plugin* self)
{
	api = bxt;
	plugin = self;
	if (api->version < 3) {
		Print("The camera needs a newer version of Bunnymod XT, with plugin API 3.");
		return 0;
	}

	recording = std::make_unique<Recording>([](const std::filesystem::path& path, const VideoFormat& format, std::string& error) {
		const auto ffmpeg = plugin_folder / "ffmpeg.exe";
		std::error_code ignored;
		if (format.ffmpeg && std::filesystem::exists(ffmpeg, ignored))
			return MakeFfmpegEncoder(ffmpeg, path, format, error);
		return MakeMp4Encoder(path, format, error);
	});
	game = std::make_unique<BxtGame>(api, plugin, *recording);
	view = std::make_unique<Camera>(*game);
	mixer = std::make_unique<Mixer>(*game);
	plugin_folder = Folder();
	OpenSaves();
	OpenKinds();
	OpenPresets();

	if (!MakeCvars())
		return 0;
	if (!usage::AddCommands(Commands()))
		return 0;

	for (const auto& function : Functions())
		if (!api->hook_bxt(plugin, function.name, function.detour, function.next)) {
			Print(std::string("This version of Bunnymod XT doesn't have ") + function.name + ", which the camera needs.");
			return 0;
		}

	// The game also needs its keys while a demo plays, when the keybinds are off.
	if (api->version >= 9)
		api->always_get_keys(plugin);
	if (HasSharedMenus()) {
		api->on(plugin, BXT_EVENT_KEY, MenuKey, nullptr);
		api->on(plugin, BXT_EVENT_MOUSE_LOST, MenuMouseLost, nullptr);
	}
	api->on(plugin, BXT_EVENT_HUD, Hud, nullptr);
	api->on(plugin, BXT_EVENT_WORLD, World, nullptr);
	api->on(plugin, BXT_EVENT_MAP, MapLoaded, nullptr);
	api->on(plugin, BXT_EVENT_FRAME, Frame, nullptr);
	api->on(plugin, BXT_EVENT_UNLOAD, Unload, nullptr);
	StartMenuTyping();
	return 1;
}
