#include "symbols.hpp"

#include <cmath>

namespace camera
{
	namespace
	{
		constexpr int BAR = 2;

		// Every row is one rectangle, because the menu can only draw these.
		void Triangle(Canvas& canvas, int x, int y, int width, int height, bool right, const Color& color)
		{
			for (int row = 0; row < height; ++row) {
				const int away = std::abs(2 * row + 1 - height); // From the middle, in half pixels.
				const int length = std::max((width * (height - away) + height / 2) / height, 1);
				canvas.Fill({ right ? x : x + width - length, y + row, length, 1 }, color);
			}
		}

		void Circle(Canvas& canvas, int x, int y, int size, const Color& color)
		{
			const float radius = size / 2.0f;
			for (int row = 0; row < size; ++row) {
				const float away = row + 0.5f - radius;
				const int half = static_cast<int>(std::lround(std::sqrt(radius * radius - away * away)));
				canvas.Fill({ x + size / 2 - half, y + row, 2 * half, 1 }, color);
			}
		}
	}

	void DrawSymbol(Canvas& canvas, Symbol symbol, const Area& area, int height, const Color& color)
	{
		if (canvas.Icon(symbol, area, color))
			return;
		const int triangle = height * 3 / 4;
		int width = height;
		if (symbol == Symbol::PREVIOUS || symbol == Symbol::NEXT)
			width = triangle + BAR + 1;
		else if (symbol == Symbol::BACK || symbol == Symbol::FORWARD)
			width = 2 * triangle;
		else if (symbol == Symbol::PLAY)
			width = triangle;
		else if (symbol == Symbol::LIST || symbol == Symbol::FOLDER)
			width = height * 5 / 4;
		const int x = area.x + (area.width - width) / 2, y = area.y + (area.height - height) / 2;
		const int bar = height / 3;
		switch (symbol) {
		case Symbol::PREVIOUS:
			canvas.Fill({ x, y, BAR, height }, color);
			Triangle(canvas, x + BAR + 1, y, triangle, height, false, color);
			break;
		case Symbol::NEXT:
			Triangle(canvas, x, y, triangle, height, true, color);
			canvas.Fill({ x + triangle + 1, y, BAR, height }, color);
			break;
		case Symbol::BACK:
		case Symbol::FORWARD:
			for (const int part : { 0, triangle })
				Triangle(canvas, x + part, y, triangle, height, symbol == Symbol::FORWARD, color);
			break;
		case Symbol::PLAY:
			Triangle(canvas, x, y, triangle, height, true, color);
			break;
		case Symbol::PAUSE:
			canvas.Fill({ x, y, bar, height }, color);
			canvas.Fill({ x + width - bar, y, bar, height }, color);
			break;
		case Symbol::LIST:
			for (const int line : { 0, (height - BAR) / 2, height - BAR })
				canvas.Fill({ x, y + line, width, BAR }, color);
			break;
		case Symbol::RECORD:
			Circle(canvas, x, y, height, color);
			break;
		case Symbol::STOP:
			canvas.Fill({ x, y, width, height }, color);
			break;
		case Symbol::FOLDER: {
			// The tab at the top left, and the front with a gap above it.
			const int tab = std::max(height / 5, 2);
			canvas.Fill({ x, y, width * 2 / 5, tab }, color);
			canvas.Fill({ x, y + tab, width, 2 }, color);
			canvas.Fill({ x, y + tab + 3, width, height - tab - 3 }, color);
			break;
		}
		case Symbol::MINUS:
		case Symbol::PLUS:
			canvas.Fill({ x, y + (height - BAR) / 2, width, BAR }, color);
			if (symbol == Symbol::PLUS)
				canvas.Fill({ x + (width - BAR) / 2, y, BAR, height }, color);
			break;
		case Symbol::LOCKED:
		case Symbol::UNLOCKED: {
			// The body, and a handle that is open at one side.
			const int body = height, thick = std::max(height / 6, 2), top = height * 9 / 20, left = area.x + (area.width - body) / 2;
			const int inner = left + body / 6, right = left + body - body / 6 - thick;
			canvas.Fill({ left, y + top, body, height - top }, color);
			canvas.Fill({ inner, y, right + thick - inner, thick }, color);
			canvas.Fill({ inner, y + thick, thick, symbol == Symbol::LOCKED ? top - thick : thick }, color);
			canvas.Fill({ right, y + thick, thick, top - thick }, color);
			break;
		}
		case Symbol::PIN: {
			// Its head, a thinner part, a wide edge, and the needle.
			const int middle = area.x + area.width / 2, part = std::max(height / 6, 1);
			const auto fill = [&](int half, int from, int to) { canvas.Fill({ middle - half, y + from, 2 * half, to - from }, color); };
			fill(2 * part, 0, part);
			fill(part + part / 2, part, height / 2);
			fill(3 * part, height / 2, height / 2 + part);
			fill(1, height / 2 + part, height);
			break;
		}
		case Symbol::CLOSE:
			break; // Only with icons.
		}
	}
}
