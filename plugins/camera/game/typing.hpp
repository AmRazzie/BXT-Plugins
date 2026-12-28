// What the player types, with their own keyboard layout. The engine only tells which key of a US keyboard was pressed.
#pragma once

#include <string>

namespace camera
{
	// Calls this with each typed character, as UTF-8, and with an empty text for a key that types nothing. So
	// whoever listens knows whether typed text arrives at all.
	void StartTyping(void (*typed)(const std::string& text));
	void StopTyping();
}
