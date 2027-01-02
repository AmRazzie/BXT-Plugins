// Gives the keys and the mouse of the game to the menu, with the rules of the camera plugin: the player holds a key for the
// pointer and the keys of the menu, and plays on with everything else.
#pragma once

#include <string>
#include <vector>

namespace hli::input
{
	// Returns false if a function that this needs is missing.
	bool Hook();
	void StopHooks();

	void ToggleMenu();
	// Closes the menu until the player clicks a monster in the level. Returns why that's not possible.
	std::string StartPicking();
	bool PointerOut();
	// The names of the keys that always move the player.
	std::vector<std::string> PlayerKeys();

	void Frame(); // Every frame, also without a HUD.
	// A key while this plugin has the shared pointer, and that the pointer went to something else.
	void Key(const std::string& name);
	void PointerLost();
	// The menu and what belongs to it. Called where texts in the level are drawn, so the shared pointer comes above it.
	void DrawOverlay();
}
