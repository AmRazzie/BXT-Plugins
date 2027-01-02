// How the menu looks.
#pragma once

#include <algorithm>
#include <string>

#include "menu.hpp"

namespace camera
{
	// These are changed to the player's colors for all menus, if the plugin system has that.
	inline Color BACKGROUND{ 0.05f, 0.05f, 0.06f };
	inline Color DARK{ 0, 0, 0, 0.5f };
	inline Color BUTTON{ 1, 1, 1, 0.08f };
	inline Color HOVER{ 1, 0.63f, 0, 0.35f };
	inline Color SELECTED{ 1, 0.63f, 0, 0.22f };
	// In a list with headers. It has to look different from the headers themselves.
	inline Color SELECTED_IN_BOX{ 1, 0.63f, 0, 0.14f };
	inline Color ACCENT{ 1, 0.69f, 0.1f };
	inline Color WHITE{ 0.95f, 0.95f, 0.95f };
	inline Color GRAY{ 0.62f, 0.62f, 0.62f };
	inline Color DISABLED{ 0.36f, 0.36f, 0.36f };
	inline Color RED{ 0.88f, 0.25f, 0.18f };

	inline Color TITLE{ 0.14f, 0.15f, 0.17f };
	inline Color EDGE{ 0.34f, 0.36f, 0.38f };
	inline Color DIVIDER{ 0.21f, 0.22f, 0.24f };

	constexpr int PANEL_RADIUS = 7, RADIUS = 4;
	constexpr int GAP = 8;
	constexpr int COLUMNS = 4;
	constexpr int MOST_ROWS = 12;
	constexpr int BAR_WIDTH = 6;

	// Cuts what doesn't fit.
	inline std::string Fit(Canvas& canvas, std::string text, int width)
	{
		if (canvas.TextWidth(text) <= width)
			return text;
		while (!text.empty() && canvas.TextWidth(text + "...") > width)
			text.pop_back();
		return text + "...";
	}

	constexpr int STRIP = 3; // The orange line along a box.

	// The background of a row in a list where names at the start of the line are headers. The rows below a header are
	// in its box, and folders inside it have a smaller header. The gap above a header is inside its row, so that all rows
	// stay the same size. Returns whether it's a header at the start of the line.
	inline bool DrawBox(Canvas& canvas, const Area& row, const std::string& text, bool folder, bool in_box, bool header)
	{
		constexpr int HEADER_GAP = 4;
		if (header) {
			const Area box{ row.x, row.y + HEADER_GAP, row.width, row.height - HEADER_GAP };
			canvas.Fill(box, { ACCENT.r, ACCENT.g, ACCENT.b, 0.22f });
			canvas.Fill({ box.x, box.y, STRIP, box.height }, ACCENT);
			return true;
		}
		if (!in_box)
			return false;
		canvas.Fill(row, { 1, 1, 1, 0.06f });
		canvas.Fill({ row.x, row.y, STRIP, row.height }, ACCENT);
		if (folder) {
			const int x = canvas.TextWidth(text.substr(0, text.find_first_not_of(' '))) + GAP / 2;
			canvas.Fill({ row.x + x, row.y + 2, row.width - x, row.height - 3 }, { 1, 1, 1, 0.09f });
		}
		return false;
	}

	// The part of a row in a box that shows whether it's selected.
	inline Area InBox(const Area& row, bool header)
	{
		const int top = header ? 4 : 0;
		return { row.x + STRIP, row.y + top, row.width - STRIP, row.height - top };
	}

	inline Color SeeThrough(Color color, float transparency)
	{
		color.a *= 1 - transparency;
		return color;
	}

	inline int Clamp(int value, int min, int max)
	{
		return std::max(std::min(value, max), min);
	}
}
