// The menu in the game.
#pragma once

#include "menu.hpp"
#include "plugin.hpp"

namespace camera
{
	bool MenuOpen();
	bool MenuShowsCameras(); // It's open with that tab, or the one for their paths.
	bool MenuShowsDemos(); // It's open with any tab, or the small menu with the demos is on the screen.
	bool MenuBusy(); // The player types something or holds something with the mouse there.
	int MenuUses(); // How many times the player used the menu, also only with the mouse.
	void CloseMenu();
	void OpenPresets();
	// Typed text in the menu follows the player's keyboard layout.
	void StartMenuTyping();
	void BXT_CALL MenuCommand(bxt_plugin*, int, const char* const*, void*);
	void BXT_CALL PathMenuCommand(bxt_plugin*, int, const char* const*, void*);
	void BXT_CALL DemoMenuCommand(bxt_plugin*, int, const char* const*, void*);
	void BXT_CALL SavesMenuCommand(bxt_plugin*, int, const char* const*, void*);
	void BXT_CALL OptionsMenuCommand(bxt_plugin*, int, const char* const*, void*);
	void BXT_CALL LastMenuCommand(bxt_plugin*, int, const char* const*, void*); // Like it was when it was closed.
	void BXT_CALL GuideCommand(bxt_plugin*, int, const char* const*, void*);
	void BXT_CALL FfmpegCommand(bxt_plugin*, int, const char* const*, void*);
	void BXT_CALL HelpCommand(bxt_plugin*, int, const char* const*, void*);
	// Whether the plugin system has the tools for the look that all menus share, and one pointer for them.
	bool HasSharedMenus();
	// It shows the pointer and moves it, so the mouse isn't read for the menu.
	bool MenuPointerShared();
	void BXT_CALL MenuMouseLost(bxt_plugin*, const char*, void*);
	// A key while this plugin has the shared pointer.
	void BXT_CALL MenuKey(bxt_plugin*, const char* name, void*);
	// The mouse is for the menu, or for the detached buttons.
	bool MenuHasMouse();
	// The player hid the HUD, and holds the key for the pointer to see everything again.
	bool MenuShowsHud();
	// The player uses the pointer, but it's not on a menu. Then this is where it is.
	bool PointsBesideMenus(float& x, float& y);
	// Where it is, on a menu or not.
	void PointerPlace(float& x, float& y);
	void StopShowingHud(); // Until the key is pressed again.
	// The player chose a key for the pointer, so the game goes on normally while the menu is open and they don't hold it.
	bool MenuSharesKeys();
	// Whether a key with this command closes the menu that is open now.
	bool ClosesMenu(const std::string& command);
	// On the screen, after a recording started without it.
	void AskForFfmpeg();
	// The game turned something that looked straight ahead, and the pointer moves by as much as the mouse did for that.
	void MoveMenuPointer(cl_enginefunc_t& client, const Vec3& turned);
	// It stays away from the camera's picture, which can be empty.
	void DrawMenu(const bxt_screen& screen, const Area& picture);
	// What the plugin writes on the screen, at the top in the middle. After the menu, because it stays away from that and from
	// the picture, and starts at that height. The game has its health and ammo at the bottom, and cl_showfps in a corner.
	void DrawInfo(const bxt_screen& screen, const Area& picture, int top, std::vector<std::string> lines);
	// In every frame, also without a HUD.
	void UpdateMenu();

	// The keys that go to the menu and not to the game.
	namespace menu_keys
	{
		// Whether the open menu gets this key, whatever it does in the game.
		bool ForMenu(int key);
		// Whether this key closes the open menu.
		bool Closes(int key);
		// Returns false if the game should get it.
		bool Take(int key, int down);
		// For the menu. The key that opened it also closes it.
		void Give(int key, bool closes);
		// A key isn't held anymore. Take() also does this.
		void Release(int key);
		// For keys that do something while the game has the others. Returns false if the game should get it.
		bool PressInGame(int key, const char* binding);
		// What got the last click, for bxt_camera_status.
		std::string LastClick();
	}
}
