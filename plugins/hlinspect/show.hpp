// Draws what the player turned on.
#pragma once

#include "plugin.hpp"

namespace hli::show
{
	// What belongs to places in the level. Cameras show other views of it, and then this is called once for each of them.
	void Labels();
	void World();
	// Tracks the monster in the middle of the screen when the HUD is drawn the next time. In a demo there are no entities to
	// aim at, and the picture can be from any camera.
	void TrackMiddle(const std::string* name);
	// Only once in a frame.
	void Hud();
}
