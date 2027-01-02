// The symbols on the buttons for demos, and the pin and the locks.
#pragma once

#include "menu.hpp"

namespace camera
{
	enum class Symbol { PREVIOUS, BACK, PLAY, PAUSE, FORWARD, NEXT, LIST, RECORD, STOP, PIN, MINUS, PLUS, FOLDER, LOCKED, UNLOCKED, CLOSE };
	// In the middle of this area, with this height.
	void DrawSymbol(Canvas& canvas, Symbol symbol, const Area& area, int height, const Color& color);
}
