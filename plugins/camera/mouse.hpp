#pragma once

namespace camera
{
	// How far the mouse moved since the last call, in pixels. Moves the pointer back to the middle of the game's window.
	// Returns false if the player uses another window.
	bool ReadMouse(int& x, int& y);
}
