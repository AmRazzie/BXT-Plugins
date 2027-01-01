// Clicking monsters in the level, the same way as in the camera plugin. All of them have a frame while the pointer is out, green
// if it's tracked, and the orange one is what a click takes. The mouse wheel goes to the next one.
#pragma once

#include <optional>

#include "known.hpp"
#include "menu.hpp"

namespace hli::pick
{
	// For BXT_EVENT_WORLD, which comes for every view of the level. This is where its eyes are.
	void KeepEyes();
	// For BXT_EVENT_LABELS, which also comes for every view. Only call it while the pointer is out, because it takes longer.
	void FindInView();
	// The HUD was drawn.
	void EndFrame();

	void Reset();
	void Step(int direction);
	// Nothing if there's no monster under the pointer.
	std::optional<KnownMonster> Chosen();
	void Draw(Canvas& canvas, float x, float y);
}
