#include "level_draw.hpp"

#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#endif
#include <GL/gl.h>

namespace camera
{
	LevelView GetLevelView()
	{
		LevelView view;
		glGetFloatv(GL_PROJECTION_MATRIX, view.projection);
		glGetFloatv(GL_MODELVIEW_MATRIX, view.view);
		glGetFloatv(GL_DEPTH_RANGE, view.depth_range);
		glGetIntegerv(GL_VIEWPORT, view.viewport);
		glGetIntegerv(GL_DEPTH_FUNC, &view.depth_test);
		return view;
	}

	void DrawInLevel(const std::vector<LevelLines>& lines, const LevelView& view)
	{
		glPushAttrib(GL_ALL_ATTRIB_BITS);
		for (const auto capability : { GL_TEXTURE_2D, GL_ALPHA_TEST, GL_BLEND, GL_FOG, GL_LIGHTING, GL_LINE_STIPPLE })
			glDisable(capability);
		glEnable(GL_DEPTH_TEST);
		glDepthFunc(static_cast<GLenum>(view.depth_test));
		glDepthRange(view.depth_range[0], view.depth_range[1]);
		glDepthMask(GL_FALSE);
		glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
		glViewport(view.viewport[0], view.viewport[1], view.viewport[2], view.viewport[3]);
		glMatrixMode(GL_PROJECTION);
		glPushMatrix();
		glLoadMatrixf(view.projection);
		glMatrixMode(GL_MODELVIEW);
		glPushMatrix();
		glLoadMatrixf(view.view);

		for (const auto& group : lines) {
			glColor4f(group.color.r, group.color.g, group.color.b, group.color.a);
			glLineWidth(group.width);
			glBegin(GL_LINES);
			for (size_t i = 0; i + 2 < group.vertices.size(); i += 3)
				glVertex3fv(&group.vertices[i]);
			glEnd();
		}

		glMatrixMode(GL_MODELVIEW);
		glPopMatrix();
		glMatrixMode(GL_PROJECTION);
		glPopMatrix();
		glPopAttrib();
	}
}
