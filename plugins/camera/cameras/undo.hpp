// Takes back changes to the cameras.
#pragma once

#include <string>
#include <vector>

#include "saved.hpp"

namespace camera
{
	// What the player did between these, such as "moving the camera \"1\"". It's empty if there's no real difference.
	std::string Difference(const std::vector<SavedCamera>& before, const std::vector<SavedCamera>& after);

	// In every frame. A change counts when the player is done with it, so that dragging a slider is only one.
	void WatchChanges();
	bool CanUndo();
}
