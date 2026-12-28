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
	int PlaceAt(float part, int room);

	// For each group of buttons, the names of the first ones, such as "cameras=place,add controls=view".
	std::map<std::string, std::vector<std::string>> ReadOrders(const std::string& text);
	std::string OrdersText(const std::map<std::string, std::vector<std::string>>& orders);

	// The sizes that the player chose, such as "menu=26.5x12 demos=11x7". The width is in rows of a list, and 0 is the normal
	// one. For groups of buttons it's how many are in a row.
	struct Size
	{
		float width = 0;
		int rows = 0;
	};
	std::map<std::string, Size> ReadSizes(const std::string& text);
	std::string SizesText(const std::map<std::string, Size>& sizes);

	// Such as "My_menu=1,0.5,0.3,2,view,record": if it's shown, its place, how many buttons are in a row, and these.
	std::vector<OwnMenu> ReadOwnMenus(const std::string& text);
	std::string OwnMenusText(const std::vector<OwnMenu>& menus);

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
