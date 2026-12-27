// Lines in the level that aren't only for the player's view.
#pragma once

#include <vector>

#include "menu.hpp"

namespace camera
{
	// How the engine draws a view, so that something can be drawn into it later.
	struct LevelView
	{
		float projection[16] = {}, view[16] = {}, depth_range[2] = {};
		int viewport[4] = {}, depth_test = 0;
	};

	struct LevelLines
	{
		std::vector<float> vertices; // Two points with three numbers for every line.
		Color color;
		float width;
	};

	// The view that the engine draws now.
	LevelView GetLevelView();
	// Walls hide the lines, as long as nothing else was drawn after this view.
	void DrawInLevel(const std::vector<LevelLines>& lines, const LevelView& view);
}
