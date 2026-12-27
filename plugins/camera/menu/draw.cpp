#include "menu.hpp"

#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#endif
#include <GL/gl.h>

namespace camera
{
	namespace
	{
		void Begin(const Color& color)
		{
			glPushAttrib(GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT | GL_CURRENT_BIT | GL_LINE_BIT);
			glDisable(GL_TEXTURE_2D);
			glDisable(GL_ALPHA_TEST);
			glEnable(GL_BLEND);
			glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
			glColor4f(color.r, color.g, color.b, color.a);
		}
	}

	void FillRectangle(const Area& area, const Color& color)
	{
		FillBox({ static_cast<float>(area.x), static_cast<float>(area.y), static_cast<float>(area.x + area.width),
			static_cast<float>(area.y + area.height) }, color);
	}

	void FillBox(const Line& corners, const Color& color)
	{
		Begin(color);
		glBegin(GL_QUADS);
		glVertex2f(corners.x1, corners.y1);
		glVertex2f(corners.x2, corners.y1);
		glVertex2f(corners.x2, corners.y2);
		glVertex2f(corners.x1, corners.y2);
		glEnd();
		glPopAttrib();
	}

	void DrawLines(const std::vector<Line>& lines, float width, const Color& color)
	{
		if (width <= 0)
			return;
		Begin(color);
		glLineWidth(width);
		glBegin(GL_LINES);
		for (const auto& line : lines) {
			glVertex2f(line.x1, line.y1);
			glVertex2f(line.x2, line.y2);
		}
		glEnd();
		glPopAttrib();
	}
}
