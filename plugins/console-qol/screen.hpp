#pragma once

namespace console
{
	// The part of the plugin's own console that needs Windows and OpenGL: it draws the window over everything else, and
	// gives it the keys and the mouse. On other systems these do nothing.
	void UpdateScreen(bool enabled, bool in_map);
	void StopScreen();
	// Opens or closes the window. Returns false if it can't be used now.
	bool ToggleWindow();
	// Where it is with finding and drawing everything, for reporting problems.
	void PrintScreenStatus();
}
