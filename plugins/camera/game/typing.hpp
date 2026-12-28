// What the player types, with their own keyboard layout. The engine only tells which key of a US keyboard was pressed.
#pragma once

#include <string>

namespace camera
{
	// Calls this with each typed character, as UTF-8. It returns false where that isn't possible.
	bool StartTyping(void (*typed)(const std::string& text));
	void StopTyping();
}
