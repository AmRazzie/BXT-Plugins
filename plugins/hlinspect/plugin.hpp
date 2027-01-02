// HLInspect as a plugin: shows what the monsters are doing and why.
// Original: https://github.com/hobokenn/hlinspect
//
// HLInspect is licensed under the GNU GPL version 3, and so is this port. See LICENSE.txt.
//
// What all parts share. game.cpp reads the game, scene.cpp makes plain structs of that, demo.cpp saves these in demos and has
// them again later, track.cpp remembers monsters, show.cpp draws them, and menu.cpp, pages.cpp, input.cpp and pick.cpp are the menu.
#pragma once

#include <cmath>
#include <string>
#include <vector>

#include <bxt_plugin.h>
#include <hlsdk.hpp>

namespace hli
{
	extern const bxt_api* api;
	extern bxt_plugin* plugin;

	struct Vec3
	{
		float x = 0, y = 0, z = 0;

		Vec3 operator+(const Vec3& o) const { return { x + o.x, y + o.y, z + o.z }; }
		Vec3 operator-(const Vec3& o) const { return { x - o.x, y - o.y, z - o.z }; }
		Vec3 operator*(float by) const { return { x * by, y * by, z * by }; }
		bool operator==(const Vec3& o) const { return x == o.x && y == o.y && z == o.z; }
		bool operator!=(const Vec3& o) const { return !(*this == o); }
		float Length() const { return std::sqrt(x * x + y * y + z * z); }
	};

	inline Vec3 Vector3(const float* place)
	{
		return { place[0], place[1], place[2] };
	}

	// What the player chose for one monster. This wins over everything that is for more of them.
	enum class Choice { NONE, TRACKED, HIDDEN };

	// All variables. The ones with hli_menu in their name are only for the menu.
	extern struct Cvars
	{
		bxt_cvar *hide, *track_all, *types, *excluded, *text, *dead, *spawnflags, *squads, *nodes, *node_links, *cine, *cine_possess, *routes, *bbox, *sounds,
			*sound_range, *sound_links, *bigmomma, *demo, *preset_auto;
		bxt_cvar *menu_position, *menu_size, *menu_keys, *menu_keep_pointer;
	} cvars;

	bool On(bxt_cvar* cvar);
	float Number(bxt_cvar* cvar, float min, float max);
	std::string Text(bxt_cvar* cvar);
	void Set(bxt_cvar* cvar, const std::string& value);
	void Print(const std::string& text);
	// Like printf with %g.
	std::string Short(float number);
	std::string Lower(std::string text);

	cl_enginefunc_t* Client();
	bool InDemo();
	bool Recording();
	float GameTime();
	std::string Map();
	double Now(); // Real seconds.
	bool Hidden(); // The player has hidden this plugin, or turned off the keybinds of all plugins.
	bool KeysOff();
	bxt_menu_look Look(); // The look that the player has chosen for all menus.

	bool AddCommands(); // Returns false if a name is taken.
	// These come from the commands and from the menu. The texts are for the player.
	void ShowAllRadius(bool on);
	bool AllRadius();
}
