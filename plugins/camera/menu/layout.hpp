// Where the detached buttons are on the screen.
#pragma once

#include <map>
#include <string>
#include <vector>

#include "menu.hpp"

namespace camera
{
	// Two numbers from 0 to 1, as parts of the room on the screen.
	bool ReadPosition(const std::string& text, float& x, float& y);
	std::string PositionText(float x, float y, int digits = 3);
	float Part(float place, int room);
	int Place(float part, int room);

	// For each button that isn't where it was at first, such as "add=0.1,0.25 rename=hidden lock=0.5,1,hidden".
	std::map<std::string, Spot> ReadSpots(const std::string& text);
	std::string SpotsText(const std::map<std::string, Spot>& spots);

	bool Overlap(const Area& a, const Area& b);
	// How many pixels they share.
	int Shared(const Area& a, const Area& b);

	struct Snapped
	{
		Area area;
		int line_x = -1, line_y = -1; // Where it snapped to, or -1.
	};
	// To the edges and the center of the screen, and to the others close to it, if it's not more than this many pixels away.
	Snapped Snap(Area moved, const std::vector<Area>& others, const Area& screen, int reach, int gap);
	// To the nearest place on the screen next to the other one. If there's none, it stays.
	Area MoveAway(const Area& moved, const Area& other, const Area& screen, int gap);
	// From 0 at the top left to 8 at the bottom right.
	Area AtPlace(int place, int width, int height, const Area& screen, int gap);
}
