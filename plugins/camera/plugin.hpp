// What all parts of the plugin share. The parts are in their own folders:
// cameras: placing, moving and drawing the cameras.
// video: recording their view and its sound.
// demos: finding, playing and recording demos.
// menu: the menu for all of these.
// game: what they need from the game.
#pragma once

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "game.hpp"
#include "camera.hpp"
#include "recording.hpp"
#include "sound.hpp"

namespace camera
{
	constexpr int MARGIN = 10;
	constexpr float MIN_FOV = 10, MAX_FOV = 150;
	constexpr int STOP = 1 << 5; // SND_STOP

	extern const bxt_api* api;
	extern bxt_plugin* plugin;
	extern std::unique_ptr<BxtGame> game;
	extern std::unique_ptr<Camera> view;
	extern std::unique_ptr<Mixer> mixer;
	extern std::unique_ptr<Recording> recording;
	extern std::filesystem::path plugin_folder;

	extern struct Cvars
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
		bxt_cvar* demo_seconds;
		bxt_cvar* demo_speed;
		bxt_cvar* demo_sort;
		bxt_cvar* demo_reset_sounds;
		bxt_cvar* hide_hud;
		bxt_cvar* crosshair;
		bxt_cvar* speed;
		bxt_cvar* select_time;
		bxt_cvar* path_start;
		bxt_cvar* path_repeat;
		bxt_cvar* path_speed;
		bxt_cvar* path_seconds;
		bxt_cvar* cones;
		bxt_cvar* cones_long;
		bxt_cvar* ray;
		bxt_cvar* path_show;
		bxt_cvar* path_show_in_picture;
		bxt_cvar* follow_distance;
		bxt_cvar* follow_height;
		bxt_cvar* follow_smooth;
		bxt_cvar* follow_steady;
		bxt_cvar* follow_level;
		bxt_cvar* follow_wait;
		bxt_cvar* follow_stop;
		bxt_cvar* follow_stop_time;
		bxt_cvar* follow_side;
		bxt_cvar* follow_tilt;
		bxt_cvar* follow_keep_angle;
		bxt_cvar* orbit_player;
		bxt_cvar* auto_on;
		bxt_cvar* auto_use;
		bxt_cvar* drawings;
		bxt_cvar* grid;
		bxt_cvar* in_grid;
		bxt_cvar* auto_when;
		bxt_cvar* auto_seconds;
		bxt_cvar* auto_lost;
		bxt_cvar* auto_random;
		bxt_cvar* default_auto_when;
		bxt_cvar* default_auto_seconds;
		bxt_cvar* default_auto_lost;
		bxt_cvar* default_auto_random;
		bxt_cvar* default_select_time;
		bxt_cvar* default_belongs;
		bxt_cvar* default_distance;
		bxt_cvar* default_height;
		bxt_cvar* default_smooth;
		bxt_cvar* default_steady;
		bxt_cvar* default_level;
		bxt_cvar* default_wait;
		bxt_cvar* default_stop;
		bxt_cvar* default_stop_time;
		bxt_cvar* default_keep_angle;
		bxt_cvar* menu_speed;
		bxt_cvar* menu_keys;
		bxt_cvar* open_keys;
		bxt_cvar* menu_simple;
		bxt_cvar* game_keys;
		bxt_cvar* menu_position;
		bxt_cvar* menu_transparency;
		bxt_cvar* buttons_position;
		bxt_cvar* buttons_transparency;
		bxt_cvar* buttons_layout;
		bxt_cvar* buttons_columns;
		bxt_cvar* buttons_order;
		bxt_cvar* controls_position;
		bxt_cvar* controls_columns;
		bxt_cvar* demos_position;
		bxt_cvar* last_preset; // Of a new camera.
		bxt_cvar* menu_sizes;
		bxt_cvar* own_menus;
		bxt_cvar* guide_step; // See MenuActions::GuideStep().
		bxt_cvar* record_fps;
		bxt_cvar* record_bitrate;
		bxt_cvar* record_sound;
		bxt_cvar* record_sound_from;
		bxt_cvar* record_sound_file;
		bxt_cvar* record_view;
		bxt_cvar* record_hud;
		bxt_cvar* record_ffmpeg;
		bxt_cvar* record_encoder;
		bxt_cvar* record_codec;
		bxt_cvar* record_quality;
		bxt_cvar* record_height;
	} cvars;

	// A function of the game that the plugin puts its own one in front of. Bunnymod XT has the same names.
	struct Function
	{
		const char* name;
		void* detour;
		void** next; // What it calls after its own code.
		const char* without; // What doesn't work without it.
	};

#define FUNCTION(module, name, without) \
	{ module ":" #name, reinterpret_cast<void*>(name), reinterpret_cast<void**>(&next_##name), without }

	struct Command
	{
		const char* name;
		bxt_command_fn function;
	};

	// Also shows it in the menu, if the command comes from there.
	void Print(const std::string& text);
	extern std::string* printed;

	bool Enabled(bxt_cvar* cvar);
	// The player has hidden everything of this plugin, or turned off the keybinds of all plugins. From plugin API 9.
	bool PluginHidden();
	bool KeysOff();
	// The same, or the player has hidden all HUDs with this plugin.
	bool NoHud();
	// The HUDs of the game and of Bunnymod XT are hidden now. They show for as long as the player holds the key for the pointer.
	bool GameHudHidden();
	// Also replaces values that aren't numbers.
	float Number(bxt_cvar* cvar, float min, float max);
	void SetNumber(bxt_cvar* cvar, float number);
	std::string Text(bxt_cvar* cvar);
	std::string LowerText(bxt_cvar* cvar);

	double Now();
	std::string NumberText(double number);
	std::string DateText();
	// Names can have spaces, with or without quotes.
	std::string JoinName(int argc, const char* const* argv);

	std::string Map();
	// The same, but it tells the player if there's none.
	std::string LoadedMap();

	// In the font that the plugin writes with, in pixels.
	int TextWidth(const std::string& text);

	bool HasFunction(const char* name);
	// Without Bunnymod XT and other plugins.
	void CallGame(const char* name);
	// For the functions that Bunnymod XT doesn't hook.
	template<typename T>
	bool Hook(T* target, T* detour, T** original)
	{
		return target && api->hook(plugin, reinterpret_cast<void*>(target), reinterpret_cast<void*>(detour),
			reinterpret_cast<void**>(original));
	}
	// Tells what doesn't work in this version of the game, once.
	void TellMissing();
}
