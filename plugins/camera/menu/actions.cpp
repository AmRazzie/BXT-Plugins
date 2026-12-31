#include "actions.hpp"

#include "style.hpp"

#include <algorithm>
#include <iterator>

#include <hlsdk.hpp>
#include "HLSDK/public/keydefs.h"

namespace camera
{
	// These work on every tab, and their buttons are always in the same place.
	const std::vector<ActionInfo> COMMON_ACTIONS = {
		{ MenuAction::FREECAM, "Freecam", "fly", 'f' },
		{ MenuAction::SWITCH, "Switch view", "view", 'c' },
		{ MenuAction::GRID, "Camera grid", "grid", 0 },
		{ MenuAction::PREVIOUS, "Previous camera", "previous", 0 },
		{ MenuAction::NEXT, "Next camera", "next", 'x' },
		{ MenuAction::RECORD, "Record video", "record", 'v' },
		{ MenuAction::PICTURE, "Hide picture", "picture", 'h' },
		{ MenuAction::DEMO_PAUSE, "Pause", "demo_pause", K_SPACE },
		{ MenuAction::DEMO_BACK, "Back", "demo_back", ',' },
		{ MenuAction::DEMO_FORWARD, "Forward", "demo_forward", '.' },
		{ MenuAction::HIDE_HUD, "Hide HUD", "hud", 'u' },
		// These have no button.
		{ MenuAction::OPTIONS, "Options", "options", 'o' },
		{ MenuAction::TAB, "Next tab", "tab", K_TAB },
		{ MenuAction::SEARCH, "Search", "search", 'i' },
		{ MenuAction::SIMPLE, "Simple or all settings", "simple", 0 },
		{ MenuAction::GUIDE, "Start guide", "guide", 0 },
		{ MenuAction::DETACH, "Pin buttons", "detach", 0 },
		{ MenuAction::DETACH_CONTROLS, "Pin controls", "detach_controls", 0 },
		{ MenuAction::DETACH_DEMOS, "Pin demo menu", "detach_demos", 0 },
		{ MenuAction::POINTER, "Keybind to use the mouse", "pointer", K_ALT },
		{ MenuAction::CLOSE, "Close", "", K_ESCAPE },
	};

	// An action that's on more than one tab has the same name there, so it has the same key.
	const std::vector<ActionInfo> TAB_ACTIONS[TAB_COUNT] = {
		{
			{ MenuAction::ADD, "New camera", "add", 'n' },
			{ MenuAction::PLACE, "Place last preset", "place", 'p' },
			{ MenuAction::CONTROL, "Control camera", "control", 0 },
			{ MenuAction::TURN, "Turn with mouse", "turn", 't' },
			{ MenuAction::AUTO, "Auto switching", "switching", 'a' },
			{ MenuAction::MOMENT, "Switch now", "moment", 'j' },
			{ MenuAction::RENAME, "Rename", "rename", 'r' },
			{ MenuAction::REMOVE, "Remove", "remove", K_DEL },
			{ MenuAction::LOCK, "Lock camera", "lock", 'k' },
			{ MenuAction::UNDO, "Undo", "undo", K_BACKSPACE },
			{ MenuAction::SAVE_NEW, "Save as new", "save", 's' },
			{ MenuAction::LOAD_SAVE, "Load", "load", 'l' },
			{ MenuAction::DEFAULTS, "Use defaults", "defaults", 'd' },
			{ MenuAction::MAKE_DEFAULT, "Make default", "make_default", 'm' },
			{ MenuAction::SETTINGS, "Camera settings", "", 0 },
			{ MenuAction::SCROLL, "Hold and scroll to zoom", "scroll", 0 },
			{ MenuAction::HOLD_TURN, "Hold to turn camera", "hold_turn", K_MOUSE1 + 2 },
		},
		{
			{ MenuAction::PATH_ADD, "New point", "path_add", K_INS },
			{ MenuAction::PATH_SET, "Move point", "path_set", K_HOME },
			{ MenuAction::PATH_REMOVE, "Remove point", "path_remove", 'z' },
			{ MenuAction::PATH_PLAY, "Play campath", "path_play", 'g' },
			{ MenuAction::PATH_CLEAR, "Remove campath", "path_clear", 0 },
			{ MenuAction::UNDO, "Undo", "undo", K_BACKSPACE },
			{ MenuAction::SAVE_NEW, "Save as new", "save", 's' },
		},
		{
			{ MenuAction::PLAY, "Play", "", K_ENTER },
			{ MenuAction::PLAY_FOLDER, "Play folder", "play_folder", 'g' },
			{ MenuAction::PREVIOUS_DEMO, "Previous", "previous_demo", 'q' },
			{ MenuAction::NEXT_DEMO, "Next", "next_demo", 'e' },
			{ MenuAction::DEMO_SLOWER, "Slower", "demo_slower", 0 },
			{ MenuAction::DEMO_SPEED, "Normal speed", "demo_speed", 0 },
			{ MenuAction::DEMO_FASTER, "Faster", "demo_faster", 0 },
			{ MenuAction::OPEN_FOLDER, "Game folder", "game_folder", 0 },
			{ MenuAction::RECORD_DEMO, "Record demo", "record_demo", 'b' },
		},
		{
			{ MenuAction::SAVE_NEW, "Save as new", "save", 's' },
			{ MenuAction::LOAD_SAVE, "Load", "load", 'l' },
			{ MenuAction::SAVE_OVER, "Save over it", "save_over", 0 },
			{ MenuAction::RENAME_SAVE, "Rename", "rename_save", 'r' },
			{ MenuAction::DELETE_SAVE, "Delete", "delete_save", K_DEL },
			{ MenuAction::SAVES_FOLDER, "Open folder", "saves_folder", 0 },
		},
		{},
	};

	// Everything that has a key on a tab.
	std::vector<ActionInfo> Together(const std::vector<ActionInfo>& own)
	{
		auto all = own;
		all.insert(all.end(), COMMON_ACTIONS.begin(), COMMON_ACTIONS.end());
		return all;
	}
	const std::vector<ActionInfo> ACTIONS[TAB_COUNT] = {
		Together(TAB_ACTIONS[0]), Together(TAB_ACTIONS[1]), Together(TAB_ACTIONS[2]), Together(TAB_ACTIONS[3]), Together(TAB_ACTIONS[4]),
	};

	const std::vector<MenuAction> COMMON_BUTTONS = {
		MenuAction::FREECAM, MenuAction::SWITCH, MenuAction::GRID, MenuAction::PREVIOUS, MenuAction::NEXT, MenuAction::RECORD, MenuAction::PICTURE, MenuAction::HIDE_HUD,
	};

	std::vector<MenuAction> OwnButtons(MenuTab tab, MenuPage page)
	{
		switch (tab) {
		case MenuTab::CAMERAS:
			if (page == MenuPage::KINDS)
				return { MenuAction::ADD, MenuAction::SETTINGS, MenuAction::REMOVE };
			return { MenuAction::ADD, MenuAction::PLACE, MenuAction::CONTROL, MenuAction::REMOVE, MenuAction::LOCK, MenuAction::UNDO,
				// Not every camera has this one, so the others stay where they are without it.
				MenuAction::TURN };
		case MenuTab::PATH:
			return { MenuAction::PATH_ADD, MenuAction::PATH_SET, MenuAction::PATH_REMOVE, MenuAction::PATH_PLAY, MenuAction::PATH_CLEAR, MenuAction::UNDO };
		case MenuTab::DEMOS:
			return { MenuAction::PLAY, MenuAction::PLAY_FOLDER, MenuAction::PREVIOUS_DEMO, MenuAction::NEXT_DEMO,
				MenuAction::DEMO_PAUSE, MenuAction::DEMO_BACK, MenuAction::DEMO_FORWARD,
				MenuAction::DEMO_SLOWER, MenuAction::DEMO_SPEED, MenuAction::DEMO_FASTER,
				MenuAction::OPEN_FOLDER, MenuAction::RECORD_DEMO };
		case MenuTab::SAVES:
			return { MenuAction::SAVE_NEW, MenuAction::LOAD_SAVE, MenuAction::SAVE_OVER, MenuAction::RENAME_SAVE, MenuAction::DELETE_SAVE,
				MenuAction::SAVES_FOLDER };
		default:
			return {};
		}
	}

	std::vector<MenuAction> WithoutButton(MenuTab tab)
	{
		if (tab == MenuTab::PATH)
			return { MenuAction::SAVE_NEW };
		if (tab != MenuTab::CAMERAS)
			return {};
		return { MenuAction::RENAME, MenuAction::SAVE_NEW, MenuAction::LOAD_SAVE, MenuAction::DEFAULTS, MenuAction::MAKE_DEFAULT };
	}

	// These show something in the menu.
	bool NeedsMenu(MenuAction action)
	{
		return action == MenuAction::ADD || action == MenuAction::AUTO || action == MenuAction::RENAME || action == MenuAction::PLAY
			|| action == MenuAction::PLAY_FOLDER;
	}

	bool OnlyInDemo(MenuAction action)
	{
		return action == MenuAction::PREVIOUS_DEMO || action == MenuAction::NEXT_DEMO || action == MenuAction::DEMO_PAUSE
			|| action == MenuAction::DEMO_BACK || action == MenuAction::DEMO_FORWARD || action == MenuAction::DEMO_SLOWER
			|| action == MenuAction::DEMO_SPEED || action == MenuAction::DEMO_FASTER;
	}

	int ButtonRows(const std::vector<MenuAction>& buttons, int columns)
	{
		return (static_cast<int>(buttons.size()) + columns - 1) / columns;
	}

	// All tabs have the same size, so that nothing moves away from the pointer. This one has the most buttons.
	std::vector<MenuAction> MostButtons()
	{
		return OwnButtons(MenuTab::CAMERAS, MenuPage::MAIN);
	}

	bool Has(const std::vector<MenuAction>& all, MenuAction action)
	{
		return std::find(all.begin(), all.end(), action) != all.end();
	}

	bool HasAction(MenuTab tab, MenuAction action)
	{
		const auto& all = ACTIONS[static_cast<int>(tab)];
		return std::any_of(all.begin(), all.end(), [&](const ActionInfo& info) { return info.action == action; });
	}

	// Its name in the variable for the order.
	std::string ActionName(MenuAction action)
	{
		for (const auto& all : ACTIONS)
			for (const auto& info : all)
				if (info.action == action)
					return info.name;
		return "";
	}

	// In the order that the player chose. What they never moved, such as buttons from a newer version, comes at the end.
	std::vector<MenuAction> InOrder(const std::vector<MenuAction>& buttons, const std::vector<std::string>& names)
	{
		std::vector<MenuAction> ordered;
		for (const auto& name : names)
			for (const auto action : buttons)
				if (ActionName(action) == name && !Has(ordered, action))
					ordered.push_back(action);
		for (const auto action : buttons)
			if (!Has(ordered, action))
				ordered.push_back(action);
		return ordered;
	}

	const char* OrderName(MenuTab tab)
	{
		return tab == MenuTab::PATH ? "path" : "cameras";
	}

	MenuAction ActionNamed(const std::string& name)
	{
		for (const auto& all : ACTIONS)
			for (const auto& info : all)
				if (!name.empty() && info.name == name)
					return info.action;
		return MenuAction::NONE;
	}

	std::vector<MenuAction> ForOwnMenus()
	{
		// The first ones need a list, and the others are only keys.
		const std::vector<MenuAction> without = { MenuAction::PLAY, MenuAction::PLAY_FOLDER, MenuAction::SETTINGS, MenuAction::SCROLL, MenuAction::HOLD_TURN, MenuAction::TAB,
			MenuAction::POINTER, MenuAction::CLOSE, MenuAction::RENAME_SAVE, MenuAction::DELETE_SAVE, MenuAction::GUIDE };
		std::vector<MenuAction> some;
		for (const auto& all : { COMMON_ACTIONS, TAB_ACTIONS[0], TAB_ACTIONS[1], TAB_ACTIONS[2], TAB_ACTIONS[3] })
			for (const auto& info : all)
				if (!Has(without, info.action) && !Has(some, info.action))
					some.push_back(info.action);
		return some;
	}

	std::string ActionText(MenuAction action)
	{
		const bool for_demo = OnlyInDemo(action);
		for (const auto& all : ACTIONS)
			for (const auto& info : all)
				if (info.action == action)
					return (for_demo ? "Demo: " : "") + std::string(info.text);
		return "";
	}
}
