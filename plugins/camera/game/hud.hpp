// Hiding the HUD for bxt_camera_hide_hud, and moving the crosshair for bxt_camera_crosshair.
#pragma once

#include "plugin.hpp"

namespace camera
{
	// The HUDs of the game and of Bunnymod XT aren't drawn while this exists, if the player wants that. Bunnymod XT's own
	// crosshair also isn't drawn while the plugin draws it somewhere else.
	class HiddenHud
	{
	public:
		HiddenHud();
		~HiddenHud();

	private:
		const bool all, cross;
	};

	// In every frame. The engine draws the crosshair on its own.
	void UpdateCrosshair();
	void ShowCrosshair();
	// To know what the game's crosshair looks like.
	void HookSetCrosshair();
	// The crosshair of the game, if the plugin can't move the engine's one, and bxt_cross.
	void DrawOwnCrosshairs(const bxt_screen& screen);
	std::string CrosshairStatus();

	// A variable of the game or of Bunnymod XT, or nullptr.
	cvar_t* FindVariable(const char* name);
	// Like the player chose it.
	std::string GameText(const char* name);
	float GameNumber(const char* name);
	// The same as Bunnymod XT's crosshair, but with its middle at that point. In bxt_cross.cpp.
	void DrawBxtCross(float x, float y);

	void BXT_CALL HudCommand(bxt_plugin*, int, const char* const*, void*);
	std::vector<Function> HudFunctions();
}
