// Bunnymod XT always draws bxt_cross in the middle of the screen. This draws the same somewhere else.

#include "hud.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "menu.hpp"

namespace camera
{
	namespace
	{
		// A line that goes away from the middle, from one distance to another.
		struct Direction
		{
			const char* cvar;
			float x, y;
		};
		constexpr Direction DIRECTIONS[] = {
			{ "bxt_cross_top_line", 0, -1 },
			{ "bxt_cross_bottom_line", 0, 1 },
			{ "bxt_cross_left_line", -1, 0 },
			{ "bxt_cross_right_line", 1, 0 },
		};

		bool ReadColor(const char* name, Color& color)
		{
			unsigned r, g, b;
			if (std::sscanf(GameText(name).c_str(), "%u %u %u", &r, &g, &b) != 3)
				return false;
			color = { (r & 255) / 255.0f, (g & 255) / 255.0f, (b & 255) / 255.0f, color.a };
			return true;
		}

		// The edges of a box, without drawing the corners twice.
		void AddBox(std::vector<Line>& lines, float left, float top, float right, float bottom, float half_width, bool upright)
		{
			const float x = upright ? half_width : -half_width, y = -x;
			lines.push_back({ left - x, top, right + x, top });
			lines.push_back({ left - x, bottom, right + x, bottom });
			lines.push_back({ left, top - y, left, bottom + y });
			lines.push_back({ right, top - y, right, bottom + y });
		}
	}

	void DrawBxtCross(float x, float y)
	{
		unsigned alpha;
		if (std::sscanf(GameText("bxt_cross_alpha").c_str(), "%u", &alpha) != 1)
			alpha = 255;
		if ((alpha & 255) == 0)
			return;
		Color color = { 0, 1, 0, (alpha & 255) / 255.0f };
		ReadColor("bxt_cross_color", color);

		const float size = GameNumber("bxt_cross_size"), gap = GameNumber("bxt_cross_gap");
		const float thickness = GameNumber("bxt_cross_thickness"), outline = GameNumber("bxt_cross_outline");
		const float dot = GameNumber("bxt_cross_dot_size") / 2, radius = GameNumber("bxt_cross_circle_radius");

		std::vector<Line> lines, edges;
		for (const auto& to : DIRECTIONS) {
			if (GameNumber(to.cvar) == 0)
				continue;
			const Line line = { x + to.x * gap, y + to.y * gap, x + to.x * (gap + size), y + to.y * (gap + size) };
			lines.push_back(line);
			const float side_x = to.x ? 0 : thickness / 2, side_y = to.y ? 0 : thickness / 2;
			AddBox(edges, std::min(line.x1, line.x2) - side_x, std::min(line.y1, line.y2) - side_y,
				std::max(line.x1, line.x2) + side_x, std::max(line.y1, line.y2) + side_y, outline / 2, to.x == 0);
		}
		if (dot != 0)
			AddBox(edges, x - dot, y - dot, x + dot, y + dot, outline / 2, true);
		if (outline != 0)
			DrawLines(edges, outline, { 0, 0, 0, color.a });
		if (thickness != 0)
			DrawLines(lines, thickness, color);

		if (radius > 0) {
			// The lines are at most a tenth of a pixel away from the circle.
			const int count = radius > 0.2f ? static_cast<int>(std::ceil(3.14159265f / std::acos((radius - 0.1f) / radius))) : 4;
			std::vector<Line> circle;
			for (int i = 0; i < count; ++i) {
				const float from = 6.2831853f * i / count, to = 6.2831853f * (i + 1) / count;
				circle.push_back({ x + radius * std::cos(from), y + radius * std::sin(from), x + radius * std::cos(to), y + radius * std::sin(to) });
			}
			DrawLines(circle, 1, color);
		}
		if (dot != 0) {
			ReadColor("bxt_cross_dot_color", color);
			FillBox({ x - dot, y - dot, x + dot, y + dot }, color);
		}
	}
}
