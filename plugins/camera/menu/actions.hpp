// The buttons of the menu, and their keys.
#pragma once

#include <string>
#include <vector>

#include "menu.hpp"

namespace camera
{
	struct ActionInfo
	{
		MenuAction action;
		const char* text;
		const char* name; // In the variable with the keys, or an empty text if the key is always the same.
		int key; // Or 0.
	};

	extern const std::vector<ActionInfo> COMMON_ACTIONS;
	extern const std::vector<ActionInfo> TAB_ACTIONS[TAB_COUNT];
	// Both together.
	extern const std::vector<ActionInfo> ACTIONS[TAB_COUNT];
	extern const std::vector<MenuAction> COMMON_BUTTONS;
	constexpr const char* ORDER_OF_CONTROLS = "controls";

	std::vector<MenuAction> OwnButtons(MenuTab tab, MenuPage page);
	// What only has a key and a place in the lists for a right click.
	std::vector<MenuAction> WithoutButton(MenuTab tab);
	bool NeedsMenu(MenuAction action);
	bool OnlyInDemo(MenuAction action);
	int ButtonRows(const std::vector<MenuAction>& buttons, int columns = 4);
	std::vector<MenuAction> MostButtons();
	bool Has(const std::vector<MenuAction>& all, MenuAction action);
	bool HasAction(MenuTab tab, MenuAction action);
	std::string ActionName(MenuAction action);
	// The other way around, or NONE.
	MenuAction ActionNamed(const std::string& name);
	std::vector<MenuAction> InOrder(const std::vector<MenuAction>& buttons, const std::vector<std::string>& names);
	const char* OrderName(MenuTab tab);
	// What the player can put into their own menus.
	std::vector<MenuAction> ForOwnMenus();
	// Its normal text, which also tells if it's for demos.
	std::string ActionText(MenuAction action);
}
