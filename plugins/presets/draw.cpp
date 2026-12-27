#include "draw.hpp"

#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#endif
#include <GL/gl.h>

namespace presets
{
	void FillRectangle(const Area& area, const Color& color)
	{
		glPushAttrib(GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT | GL_CURRENT_BIT);
		glDisable(GL_TEXTURE_2D);
		glDisable(GL_ALPHA_TEST);
		glEnable(GL_BLEND);
		glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
		glColor4f(color.r, color.g, color.b, color.a);
		glBegin(GL_QUADS);
		glVertex2i(area.x, area.y);
		glVertex2i(area.x + area.width, area.y);
		glVertex2i(area.x + area.width, area.y + area.height);
		glVertex2i(area.x, area.y + area.height);
		glEnd();
		glPopAttrib();
	}
}
