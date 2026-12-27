// How the menu looks.
#pragma once

#include <algorithm>
#include <string>

#include "menu.hpp"

namespace camera
{
	// The same as in the preset menu.
	inline const Color BACKGROUND{ 0.05f, 0.05f, 0.06f };
	inline const Color DARK{ 0, 0, 0, 0.5f };
	inline const Color BUTTON{ 1, 1, 1, 0.08f };
	inline const Color HOVER{ 1, 0.63f, 0, 0.35f };
	inline const Color SELECTED{ 1, 0.63f, 0, 0.22f };
	inline const Color ACCENT{ 1, 0.69f, 0.1f };
	inline const Color WHITE{ 0.95f, 0.95f, 0.95f };
	inline const Color GRAY{ 0.62f, 0.62f, 0.62f };
	inline const Color DISABLED{ 0.36f, 0.36f, 0.36f };
	inline const Color RED{ 0.88f, 0.25f, 0.18f };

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
