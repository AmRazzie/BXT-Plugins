// The part of drawing that needs OpenGL, because the plugin API can't fill rectangles on the HUD.
#pragma once

#include "menu.hpp"

namespace hli
{
	void FillRectangle(const Area& area, const Color& color);
}
