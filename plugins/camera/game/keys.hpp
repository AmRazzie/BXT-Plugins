// The keys of the game, which go to the menu and move cameras in demos.
#pragma once

#include "plugin.hpp"

namespace camera
{
	// Whether the engine tells the game about keys.
	extern bool ever_got_key;
	std::vector<Function> KeyFunctions();
}
