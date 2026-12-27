// Hiding the HUD, for bxt_camera_hide_hud.
#pragma once

#include "plugin.hpp"

namespace camera
{
	// The HUDs of the game and of Bunnymod XT aren't drawn while this exists, if the player wants that.
	class HiddenHud
	{
	public:
		HiddenHud();
		~HiddenHud();
	};

	// In every frame. The engine draws the crosshair on its own.
	void UpdateCrosshair();
	void ShowCrosshair();

	void BXT_CALL HudCommand(bxt_plugin*, int, const char* const*, void*);
	std::vector<Function> HudFunctions();
}
