#include "menu.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <iomanip>
#include <locale>
#include <map>
#include <sstream>
#include <utility>

#include <hlsdk.hpp>
#include "HLSDK/public/keydefs.h"
#include "times.hpp"

namespace camera
{
	namespace
	{
		// The same as in the preset menu.
		const Color BACKGROUND{ 0.05f, 0.05f, 0.06f, 0.92f };
		const Color DARK{ 0, 0, 0, 0.45f };
		const Color BUTTON{ 1, 1, 1, 0.08f };
		const Color HOVER{ 1, 0.63f, 0, 0.35f };
		const Color SELECTED{ 1, 0.63f, 0, 0.22f };
		const Color ACCENT{ 1, 0.69f, 0.1f };
		const Color WHITE{ 0.95f, 0.95f, 0.95f };
		const Color GRAY{ 0.62f, 0.62f, 0.62f };
		const Color DISABLED{ 0.36f, 0.36f, 0.36f };

		constexpr int GAP = 8;
		constexpr int COLUMNS = 4;
		constexpr int MOST_ROWS = 12;
		constexpr int BAR_WIDTH = 6;

		struct ActionInfo
		{
			MenuAction action;
			const char* text;
			const char* name; // In the variable with the keys, or an empty text if the key is always the same.
			int key; // Or 0.
		};

		// The buttons in rows, and the ones without a button at the end.
		const std::vector<ActionInfo> ACTIONS[TAB_COUNT] = {
			{
				{ MenuAction::ADD, "New camera", "add", 'n' },
				{ MenuAction::PLACE, "Move it here", "place", 'p' },
				{ MenuAction::CONTROL, "Fly it", "fly", 'f' },
				{ MenuAction::TURN, "Turn with mouse", "turn", 't' },
				{ MenuAction::SWITCH, "Switch view", "view", 'c' },
				{ MenuAction::NEXT, "Next camera", "next", 'x' },
				{ MenuAction::AUTO, "Switching", "switching", 'a' },
				{ MenuAction::MOMENT, "Switch now", "moment", 'j' },
				{ MenuAction::RENAME, "Rename", "rename", 'r' },
				{ MenuAction::REMOVE, "Remove", "remove", K_DEL },
				{ MenuAction::LOCK, "Lock camera", "lock", 'k' },
				{ MenuAction::PICTURE, "Hide picture", "picture", 'h' },
				{ MenuAction::SAVE_ALL, "Save all", "save", 's' },
				{ MenuAction::LOAD_ALL, "Load all", "load", 'l' },
				{ MenuAction::DEFAULTS, "Use defaults", "defaults", 'd' },
				{ MenuAction::MAKE_DEFAULT, "Make default", "make_default", 'm' },
				{ MenuAction::RECORD, "Record video", "record", 'v' },
				{ MenuAction::PAGE, "Options", "options", 'o' },
				{ MenuAction::HIDE_HUD, "Hide HUD", "hud", 'u' },
				{ MenuAction::CLOSE, "Close", "", K_ESCAPE },
				// These are only keys.
				{ MenuAction::SCROLL, "Hold it and scroll", "scroll", K_ALT },
				{ MenuAction::TAB, "Next tab", "tab", K_TAB },
			},
			// The buttons that are also on other tabs have the same names, so they have the same keys.
			{
				{ MenuAction::PATH_ADD, "New point", "path_add", K_INS },
				{ MenuAction::PATH_SET, "Move point", "path_set", K_HOME },
				{ MenuAction::PATH_REMOVE, "Remove point", "path_remove", 'z' },
				{ MenuAction::PATH_PLAY, "Play path", "path_play", 'g' },
				{ MenuAction::CONTROL, "Fly it", "fly", 'f' },
				{ MenuAction::SWITCH, "Switch view", "view", 'c' },
				{ MenuAction::NEXT, "Next camera", "next", 'x' },
				{ MenuAction::PATH_CLEAR, "Remove path", "path_clear", 0 },
				{ MenuAction::DEMO_PAUSE, "Pause", "demo_pause", K_SPACE },
				{ MenuAction::DEMO_BACK, "Back", "demo_back", ',' },
				{ MenuAction::DEMO_FORWARD, "Forward", "demo_forward", '.' },
				{ MenuAction::SAVE_ALL, "Save all", "save", 's' },
				{ MenuAction::RECORD, "Record video", "record", 'v' },
				{ MenuAction::PAGE, "Options", "options", 'o' },
				{ MenuAction::HIDE_HUD, "Hide HUD", "hud", 'u' },
				{ MenuAction::CLOSE, "Close", "", K_ESCAPE },
				{ MenuAction::TAB, "Next tab", "tab", K_TAB },
			},
			{
				{ MenuAction::PLAY, "Play", "", K_ENTER },
				{ MenuAction::PLAY_FOLDER, "Play folder", "play_folder", 'g' },
				{ MenuAction::PREVIOUS_DEMO, "Previous", "previous_demo", 'q' },
				{ MenuAction::NEXT_DEMO, "Next", "next_demo", 'e' },
				{ MenuAction::DEMO_PAUSE, "Pause", "demo_pause", K_SPACE },
				{ MenuAction::DEMO_BACK, "Back", "demo_back", ',' },
				{ MenuAction::DEMO_FORWARD, "Forward", "demo_forward", '.' },
				{ MenuAction::HIDE_HUD, "Hide HUD", "hud", 'u' },
				{ MenuAction::RECORD_DEMO, "Record demo", "record_demo", 'b' },
				{ MenuAction::WHOLE_LEVEL, "Whole level", "whole_level", 'w' },
				{ MenuAction::PAGE, "Options", "demo_options", 'o' },
				{ MenuAction::CLOSE, "Close", "", K_ESCAPE },
				{ MenuAction::TAB, "Next tab", "tab", K_TAB },
			},
		};

		// Only full rows, so what comes after them has no button.
		int ButtonRows(MenuTab tab)
		{
			return static_cast<int>(ACTIONS[static_cast<int>(tab)].size() - 1) / COLUMNS;
		}

		const char* TabName(MenuTab tab)
		{
			return tab == MenuTab::CAMERAS ? "Cameras" : tab == MenuTab::PATH ? "Path" : "Demos";
		}

		MenuTab NextTab(MenuTab tab)
		{
			return static_cast<MenuTab>((static_cast<int>(tab) + 1) % TAB_COUNT);
		}

		// In the variable with the keys, for a button that shouldn't have one.
		const std::string NO_KEY = "NONE";
		constexpr double HOLD_SECONDS = 0.8;

		const struct { int key; const char* name; } KEY_NAMES[] = {
			{ K_TAB, "TAB" }, { K_ENTER, "ENTER" }, { K_ESCAPE, "ESCAPE" }, { K_SPACE, "SPACE" },
			{ K_BACKSPACE, "BACKSPACE" }, { K_UPARROW, "UPARROW" }, { K_DOWNARROW, "DOWNARROW" },
			{ K_LEFTARROW, "LEFTARROW" }, { K_RIGHTARROW, "RIGHTARROW" }, { K_ALT, "ALT" }, { K_CTRL, "CTRL" },
			{ K_SHIFT, "SHIFT" }, { K_INS, "INS" }, { K_DEL, "DEL" }, { K_PGDN, "PGDN" }, { K_PGUP, "PGUP" },
			{ K_HOME, "HOME" }, { K_END, "END" }, { K_KP_HOME, "KP_HOME" }, { K_KP_UPARROW, "KP_UPARROW" },
			{ K_KP_PGUP, "KP_PGUP" }, { K_KP_LEFTARROW, "KP_LEFTARROW" }, { K_KP_5, "KP_5" },
			{ K_KP_RIGHTARROW, "KP_RIGHTARROW" }, { K_KP_END, "KP_END" }, { K_KP_DOWNARROW, "KP_DOWNARROW" },
			{ K_KP_PGDN, "KP_PGDN" }, { K_KP_ENTER, "KP_ENTER" }, { K_KP_INS, "KP_INS" }, { K_KP_DEL, "KP_DEL" },
			{ K_KP_SLASH, "KP_SLASH" }, { K_KP_MINUS, "KP_MINUS" }, { K_KP_PLUS, "KP_PLUS" }, { K_KP_MUL, "KP_MUL" },
			{ K_CAPSLOCK, "CAPSLOCK" }, { K_MWHEELDOWN, "MWHEELDOWN" }, { K_MWHEELUP, "MWHEELUP" }, { K_PAUSE, "PAUSE" },
			{ ';', "SEMICOLON" },
		};
		// The names that have a number at the end.
		const struct { int first, count; const char* name; } NUMBERED_KEYS[] = {
			{ K_F1, 12, "F" }, { K_MOUSE1, 5, "MOUSE" }, { K_JOY1, 4, "JOY" }, { K_AUX1, 32, "AUX" },
		};

		// These always do the same in the menu.
		bool IsFixed(int key)
		{
			const int fixed[] = { K_ESCAPE, K_ENTER, K_KP_ENTER, K_MOUSE1, K_MWHEELUP, K_MWHEELDOWN, K_UPARROW, K_DOWNARROW, K_LEFTARROW,
				K_RIGHTARROW, K_KP_UPARROW, K_KP_DOWNARROW, K_KP_LEFTARROW, K_KP_RIGHTARROW, K_PGUP, K_PGDN, K_KP_PGUP, K_KP_PGDN };
			return std::find(std::begin(fixed), std::end(fixed), key) != std::end(fixed);
		}

		// Cuts what doesn't fit.
		std::string Fit(Canvas& canvas, std::string text, int width)
		{
			if (canvas.TextWidth(text) <= width)
				return text;
			while (!text.empty() && canvas.TextWidth(text + "...") > width)
				text.pop_back();
			return text + "...";
		}

		// Draws up to two lines, split between words.
		void DrawWrapped(Canvas& canvas, int x, int y, int width, const std::string& text, const Color& color)
		{
			auto end = text.size();
			while (end != std::string::npos && end > 0 && canvas.TextWidth(text.substr(0, end)) > width)
				end = text.rfind(' ', end - 1);
			if (end == std::string::npos || end == 0)
				end = text.size();
			canvas.Text(x, y, Fit(canvas, text.substr(0, end), width), color);
			if (end < text.size())
				canvas.Text(x, y + canvas.line, Fit(canvas, text.substr(end + 1), width), color);
		}

		int Clamp(int value, int min, int max)
		{
			return std::max(std::min(value, max), min);
		}
	}

	bool Area::Has(float px, float py) const
	{
		return px >= x && px < x + width && py >= y && py < y + height;
	}

	std::string KeyName(int key)
	{
		for (const auto& name : KEY_NAMES)
			if (name.key == key)
				return name.name;
		for (const auto& name : NUMBERED_KEYS)
			if (key >= name.first && key < name.first + name.count)
				return name.name + std::to_string(key - name.first + 1);
		if (key <= ' ' || key >= K_BACKSPACE || key == '"')
			return "";
		const bool letter = key >= 'a' && key <= 'z';
		return std::string(1, static_cast<char>(letter ? key - 'a' + 'A' : key));
	}

	Menu::Menu(MenuActions& actions)
		: actions(actions)
	{
	}

	void Menu::List::Scroll(int new_first)
	{
		first = Clamp(new_first, 0, std::max(count - rows, 0));
	}

	Area Menu::List::Track() const
	{
		return { area.x + area.width - 2 * BAR_WIDTH, area.y, 2 * BAR_WIDTH, area.height };
	}

	void Menu::Open()
	{
		Close();
		open = true;
		message.clear();
		mouse_x = mouse_y = -1;
		buttons.clear();
		rows.clear();
		left_at[static_cast<int>(MenuTab::CAMERAS)] = left_at[static_cast<int>(MenuTab::PATH)] = {};
		page = MenuPage::KEYS; // So that nothing is remembered from there.
		ShowPage(MenuPage::MAIN);
	}

	void Menu::Close()
	{
		if (open && page == MenuPage::MAIN)
			left_at[static_cast<int>(tab)] = { setting, setting_list.first };
		open = false;
		typing = opened_for_adding = false;
		changed_key = -1;
		escape_since = -1;
		dragged = -1;
		moving = seeking = false;
		scrolled = nullptr;
	}

	void Menu::ShowPage(MenuPage new_page)
	{
		if (page == MenuPage::MAIN)
			left_at[static_cast<int>(tab)] = { setting, setting_list.first };
		page = new_page;
		dragged = -1;
		seeking = false;
		scrolled = nullptr;
		const auto& old = left_at[static_cast<int>(tab)];
		setting = page == MenuPage::MAIN ? old.setting : 0;
		setting_list.first = page == MenuPage::MAIN ? old.first : 0;
		show_setting = false;
		Refresh();
	}

	void Menu::ShowTab(MenuTab new_tab)
	{
		if (tab == new_tab && page == MenuPage::MAIN)
			return;
		if (page == MenuPage::MAIN)
			left_at[static_cast<int>(tab)] = { setting, setting_list.first };
		tab = new_tab;
		page = MenuPage::KEYS;
		typing = false;
		changed_key = -1;
		escape_since = -1;
		message.clear();
		ShowPage(MenuPage::MAIN);
	}

	void Menu::OpenFor(MenuAction action)
	{
		ShowTab(action >= MenuAction::PLAY ? MenuTab::DEMOS : MenuTab::CAMERAS);
		opened_for_adding = action == MenuAction::ADD;
		Run(action);
	}

	MenuAction Menu::GameAction(int key, bool demo)
	{
		ReadKeys();
		const auto find = [&](MenuTab where) {
			const auto& all = keys[static_cast<int>(where)];
			const auto found = std::find(all.begin(), all.end(), key);
			return found == all.end() ? MenuAction::NONE : ACTIONS[static_cast<int>(where)][found - all.begin()].action;
		};
		const auto camera_action = find(MenuTab::CAMERAS), path_action = find(MenuTab::PATH), demo_action = find(MenuTab::DEMOS);
		switch (demo_action) {
		case MenuAction::PREVIOUS_DEMO:
		case MenuAction::NEXT_DEMO:
		case MenuAction::DEMO_PAUSE:
		case MenuAction::DEMO_BACK:
		case MenuAction::DEMO_FORWARD:
			if (demo)
				return demo_action;
			break;
		case MenuAction::RECORD_DEMO:
			if (!demo && camera_action == MenuAction::NONE && path_action == MenuAction::NONE)
				return demo_action;
			break;
		default:
			break;
		}
		// The others of that tab are also on the one for cameras.
		if (camera_action == MenuAction::NONE && path_action >= MenuAction::PATH_ADD && path_action <= MenuAction::PATH_CLEAR)
			return path_action;
		const bool only_menu = camera_action == MenuAction::CLOSE || camera_action == MenuAction::TAB || camera_action == MenuAction::SCROLL;
		return only_menu ? MenuAction::NONE : camera_action;
	}

	bool Menu::IsScrollKey(int key)
	{
		ReadKeys();
		const auto& all = ACTIONS[static_cast<int>(MenuTab::CAMERAS)];
		const auto scroll = std::find_if(all.begin(), all.end(), [](const ActionInfo& info) { return info.action == MenuAction::SCROLL; });
		return keys[static_cast<int>(MenuTab::CAMERAS)][scroll - all.begin()] == key;
	}

	void Menu::ReadKeys()
	{
		for (int i = 0; i < TAB_COUNT; ++i) {
			keys[i].clear();
			for (const auto& action : ACTIONS[i])
				keys[i].push_back(action.key);
		}
		std::vector<bool> chosen[TAB_COUNT];
		for (int i = 0; i < TAB_COUNT; ++i)
			chosen[i].resize(keys[i].size());
		chosen_keys.clear();
		std::istringstream stream(actions.Keys());
		for (std::string word; stream >> word;) {
			const auto split = word.find('=');
			if (split == std::string::npos || split == 0)
				continue;
			const auto name = word.substr(0, split), key_name = word.substr(split + 1);
			for (int i = 0; i < TAB_COUNT; ++i)
				for (size_t action = 0; action < keys[i].size(); ++action)
					for (int key = 0; key < 256 && ACTIONS[i][action].name == name; ++key)
						if ((key ? KeyName(key) : NO_KEY) == key_name && !IsFixed(key)) {
							keys[i][action] = key;
							chosen[i][action] = true;
							chosen_keys[name] = key_name;
						}
		}
		// A button from a newer version doesn't take a key that the player gave to another one.
		for (int i = 0; i < TAB_COUNT; ++i)
			for (size_t action = 0; action < keys[i].size(); ++action)
				for (size_t other = 0; other < keys[i].size() && !chosen[i][action]; ++other)
					if (chosen[i][other] && keys[i][other] == keys[i][action])
						keys[i][action] = 0;
	}

	// In capital letters, like the names from KeyName().
	std::string Menu::OpenKeyName(MenuTab tab)
	{
		auto name = actions.OpenKey(tab);
		for (auto& letter : name)
			letter = static_cast<char>(std::toupper(static_cast<unsigned char>(letter)));
		return name;
	}

	// Gives the action of the row another key. If another action has that key, it gets the old one.
	void Menu::ChangeKey(int key)
	{
		const int row = changed_key - 1; // After the switch.
		const auto name = KeyName(key);
		if (key == K_ESCAPE) {
			// Draw() removes the key after some time, and KeyUp() keeps it before that.
			if (escape_since < 0)
				escape_since = actions.Time();
			return;
		}
		escape_since = -1;
		if (name.empty() || IsFixed(key)) {
			message = name.empty() ? "This key can't be used." : name + " always does the same in the menu. Press another key.";
			return;
		}
		changed_key = -1;
		if (row >= static_cast<int>(key_rows.size())) {
			const auto& used = keys[static_cast<int>(tab)];
			if (std::find(used.begin(), used.end(), key) != used.end()) {
				message = name + " is already used in the menu.";
				return;
			}
			const auto other = OpensTab(name);
			if (!other.empty() && OpenKeyName(tab) != name) {
				message = name + " already opens the menu with the tab \"" + other + "\".";
				return;
			}
			actions.SetOpenKey(tab, name);
			message = name + " opens and closes the menu now. What it did before is replaced.";
			return;
		}
		if (!OpensTab(name).empty()) {
			message = name + " already opens and closes the menu.";
			return;
		}
		const auto& changed = ACTIONS[static_cast<int>(tab)][key_rows[row]];
		const auto without = SetKey(changed.name, keys[static_cast<int>(tab)][key_rows[row]], key);
		message = "\"" + std::string(changed.text) + "\" is on " + name + " now." + (without.empty() ? "" : " \"" + without + "\" has no key anymore.");
		Refresh();
	}

	void Menu::RemoveKey()
	{
		const int row = std::exchange(changed_key, -1) - 1;
		escape_since = -1;
		if (row >= static_cast<int>(key_rows.size())) {
			actions.SetOpenKey(tab, "");
			message = "No key opens this page now. You can still open it with a command, or choose a key here.";
		} else {
			const auto& changed = ACTIONS[static_cast<int>(tab)][key_rows[row]];
			SetKey(changed.name, keys[static_cast<int>(tab)][key_rows[row]], 0);
			message = "\"" + std::string(changed.text) + "\" has no key now.";
		}
		Refresh();
	}

	std::string Menu::SetKey(const std::string& name, int old, int key)
	{
		std::map<std::string, int> moved = { { name, key } };
		std::string without;
		// The same button can be on more than one tab, so an action that gets the old key can need the place of another one there.
		for (bool more = key != 0; more;) {
			more = false;
			for (int i = 0; i < TAB_COUNT; ++i)
				for (size_t action = 0; action < keys[i].size(); ++action) {
					const auto& info = ACTIONS[i][action];
					const int has = keys[i][action];
					const bool taken = std::any_of(ACTIONS[i].begin(), ACTIONS[i].end(), [&](const ActionInfo& other) {
						const auto found = moved.find(other.name);
						return found != moved.end() && found->second == has;
					});
					if (!*info.name || !has || !taken || moved.count(info.name))
						continue;
					moved[info.name] = has == key ? old : key;
					if (!moved[info.name])
						without = info.text;
					more = true;
				}
		}
		auto all = chosen_keys;
		for (const auto& tab_actions : ACTIONS)
			for (const auto& info : tab_actions) {
				const auto found = moved.find(info.name);
				if (found == moved.end())
					continue;
				if (found->second == info.key)
					all.erase(info.name);
				else
					all[info.name] = found->second ? KeyName(found->second) : NO_KEY;
			}
		std::string text;
		for (const auto& action : all)
			text += (text.empty() ? "" : " ") + action.first + "=" + action.second;
		actions.SetKeys(text);
		return without;
	}

	std::string Menu::OpensTab(const std::string& key)
	{
		for (int i = 0; i < TAB_COUNT; ++i)
			if (!key.empty() && OpenKeyName(static_cast<MenuTab>(i)) == key)
				return TabName(static_cast<MenuTab>(i));
		return "";
	}

	// Commands can also change everything while the menu is open.
	void Menu::Refresh()
	{
		cameras = actions.Cameras();
		camera = actions.Selected();
		if (!moving) {
			std::istringstream position(actions.Position());
			position >> panel_x >> panel_y;
			moved = !position.fail();
		}
		ReadKeys();
		if (page == MenuPage::KEYS) {
			settings.clear();
			key_rows.clear();
			const auto add = [&](const std::string& name, const std::string& text) {
				Setting row;
				row.name = name;
				row.text = static_cast<int>(settings.size()) == changed_key ? escape_since < 0 ? "Press a key" : "Keep holding Esc" : text.empty() ? "None" : text;
				row.slider = false;
				settings.push_back(row);
			};
			add("These keys work", actions.KeysInGame() ? "In the menu and the game" : "Only in the menu");
			const auto& all = ACTIONS[static_cast<int>(tab)];
			for (size_t i = 0; i < all.size(); ++i) {
				if (!*all[i].name)
					continue;
				key_rows.push_back(static_cast<int>(i));
				add(all[i].text, KeyName(keys[static_cast<int>(tab)][i]));
			}
			add(tab == MenuTab::CAMERAS ? "Open this menu" : "Open this page", OpenKeyName(tab));
			add("All keys of the menu", "Back to normal");
		} else {
			settings = actions.Settings(tab, page);
			if (page == MenuPage::KINDS && !cameras.empty()) {
				Setting row;
				row.name = "Another kind";
				row.text = "Save this camera's settings";
				row.slider = false;
				settings.push_back(row);
			}
		}
		setting = Clamp(setting, 0, static_cast<int>(settings.size()) - 1);
		if (cameras.empty())
			typing = false;
	}

	bool Menu::Enabled(MenuAction action)
	{
		switch (action) {
		case MenuAction::NONE:
			return false;
		case MenuAction::TAB:
		case MenuAction::PAGE:
		case MenuAction::CLOSE:
			return true;
		case MenuAction::SCROLL:
			return true;
		case MenuAction::REMOVE:
			return page == MenuPage::KINDS || actions.Enabled(action);
		case MenuAction::PLAY:
			return ShowsDemos() && !settings.empty();
		case MenuAction::PLAY_FOLDER:
			return actions.Enabled(action) || (ShowsDemos() && !settings.empty());
		default:
			return actions.Enabled(action);
		}
	}

	void Menu::Run(MenuAction action)
	{
		if (!Enabled(action))
			return;
		if (page == MenuPage::AUTO && action == MenuAction::DEFAULTS)
			action = MenuAction::AUTO_DEFAULTS;
		if (page == MenuPage::AUTO && action == MenuAction::MAKE_DEFAULT)
			action = MenuAction::AUTO_MAKE_DEFAULT;
		message.clear();
		if (page == MenuPage::KINDS && action == MenuAction::ADD) {
			Step(setting, 1);
			return;
		}
		if (page == MenuPage::KINDS && action == MenuAction::REMOVE) {
			message = actions.RemoveKind(setting);
			Refresh();
			return;
		}
		switch (action) {
		case MenuAction::ADD:
			ShowPage(MenuPage::KINDS);
			break;
		case MenuAction::SCROLL:
			message = "Hold this key in the game and turn the mouse wheel to change the distance of the camera.";
			break;
		case MenuAction::CLOSE:
			Close();
			break;
		case MenuAction::TAB:
			ShowTab(NextTab(tab));
			break;
		case MenuAction::AUTO:
			ShowPage(page == MenuPage::AUTO ? MenuPage::MAIN : MenuPage::AUTO);
			break;
		case MenuAction::PAGE:
			ShowPage(page == MenuPage::MAIN ? MenuPage::OPTIONS : page == MenuPage::OPTIONS ? MenuPage::KEYS : MenuPage::MAIN);
			break;
		case MenuAction::PLAY:
			Step(setting, 1);
			break;
		case MenuAction::PLAY_FOLDER:
			message = actions.Enabled(action) ? actions.Run(action) : actions.PlayFolder(setting);
			Refresh();
			break;
		case MenuAction::RENAME:
			typing = true;
			naming_kind = false;
			typed = cameras[camera];
			break;
		default:
			message = actions.Run(action);
			Refresh();
		}
	}

	void Menu::Confirm()
	{
		while (!typed.empty() && typed.back() == ' ')
			typed.pop_back();
		message = typed.empty() ? "Type a name first." : naming_kind ? actions.SaveKind(typed) : actions.Rename(typed);
		// It tells what's wrong with the name.
		typing = !message.empty();
		Refresh();
	}

	void Menu::SelectCamera(int new_camera)
	{
		new_camera = Clamp(new_camera, 0, static_cast<int>(cameras.size()) - 1);
		if (cameras.empty() || new_camera == camera)
			return;
		message.clear();
		dragged = -1;
		actions.Select(new_camera);
		Refresh();
	}

	void Menu::SelectSetting(int new_setting)
	{
		setting = Clamp(new_setting, 0, static_cast<int>(settings.size()) - 1);
		show_setting = true;
	}

	void Menu::Step(int index, int direction)
	{
		if (index < 0 || index >= static_cast<int>(settings.size()))
			return;
		if (page == MenuPage::KINDS) {
			if (direction < 0)
				return;
			// The last one isn't a kind.
			if (!cameras.empty() && index == static_cast<int>(settings.size()) - 1) {
				typing = naming_kind = true;
				typed.clear();
				message.clear();
				return;
			}
			const size_t before = cameras.size();
			message = actions.Set(tab, page, index, 0);
			Refresh();
			if (cameras.size() == before)
				return;
			if (opened_for_adding)
				Close();
			else
				ShowPage(MenuPage::MAIN);
			return;
		}
		if (page == MenuPage::KEYS && index == 0) {
			actions.SetKeysInGame(!actions.KeysInGame());
			message = actions.KeysInGame() ? "The keys also work while the menu is closed now. Keys for moving and shooting stay as they are."
				: "The keys only work in the menu now, and do what they did before in the game.";
			Refresh();
			return;
		}
		if (page == MenuPage::KEYS && index > static_cast<int>(key_rows.size()) + 1) {
			actions.SetKeys("");
			message = "The buttons have their normal keys again.";
			Refresh();
			return;
		}
		if (page == MenuPage::KEYS) {
			changed_key = index;
			message = "Press the new key. Hold Esc to have no key, or tap it to keep the old one.";
			Refresh();
			return;
		}
		const auto& changed = settings[index];
		float value = changed.value + direction * changed.step;
		if (changed.slider) {
			value = std::min(std::max(value, changed.min), changed.max);
		} else {
			// The other end comes after the last one.
			if (value > changed.max)
				value = changed.min;
			if (value < changed.min)
				value = changed.max;
		}
		message = actions.Set(tab, page, index, value);
		Refresh();
	}

	void Menu::Drag()
	{
		const auto row = std::find_if(rows.begin(), rows.end(), [&](const Row& row) { return row.setting == dragged; });
		if (row == rows.end() || dragged >= static_cast<int>(settings.size()))
			return;
		const auto& changed = settings[dragged];
		const float part = std::min(std::max((mouse_x - row->slider.x) / std::max(row->slider.width - 1, 1), 0.0f), 1.0f);
		const float steps = std::round((changed.max - changed.min) * part / changed.step);
		const float value = std::min(changed.min + steps * changed.step, changed.max);
		if (value == changed.value)
			return;
		message = actions.Set(tab, page, dragged, value);
		Refresh();
	}

	void Menu::MovePanel()
	{
		const auto part = [](float place, int room) { return room > 0 ? std::min(std::max(place / room, 0.0f), 1.0f) : 0; };
		panel_x = part(mouse_x - hold_x, screen_width - panel.width);
		panel_y = part(mouse_y - hold_y, screen_height - panel.height);
		moved = true;
	}

	void Menu::MoveBar()
	{
		auto& list = *scrolled;
		const int room = list.area.height - list.bar.height;
		if (room > 0)
			list.Scroll(static_cast<int>(std::lround((mouse_y - hold_y - list.area.y) / room * (list.count - list.rows))));
	}

	void Menu::Click()
	{
		for (int i = 0; i < TAB_COUNT; ++i) {
			if (tabs[i].Has(mouse_x, mouse_y)) {
				ShowTab(static_cast<MenuTab>(i));
				return;
			}
		}
		if (title.Has(mouse_x, mouse_y)) {
			moving = true;
			hold_x = mouse_x - panel.x;
			hold_y = mouse_y - panel.y;
			return;
		}
		for (size_t i = 0; i < headings.size(); ++i) {
			if (!headings[i].Has(mouse_x, mouse_y))
				continue;
			auto order = actions.Order();
			const auto column = static_cast<DemoOrder::Column>(i);
			// The second click is for the other way around.
			order.reversed = order.column == column && !order.reversed;
			order.column = column;
			actions.SetOrder(order);
			setting = setting_list.first = 0;
			message.clear();
			Refresh();
			return;
		}
		if (timeline.length > 0 && timeline_area.Has(mouse_x, mouse_y)) {
			seeking = true;
			return;
		}
		for (auto list : { &camera_list, &setting_list }) {
			if (list->bar.height == 0 || !list->Track().Has(mouse_x, mouse_y))
				continue;
			scrolled = list;
			// Next to the bar, its middle goes to the pointer.
			hold_y = mouse_y >= list->bar.y && mouse_y < list->bar.y + list->bar.height ? mouse_y - list->bar.y : list->bar.height / 2.0f;
			MoveBar();
			return;
		}
		for (const auto& button : buttons) {
			if (button.area.Has(mouse_x, mouse_y)) {
				Run(button.action);
				return;
			}
		}
		if (camera_list.area.Has(mouse_x, mouse_y)) {
			const int row = camera_list.first + (static_cast<int>(mouse_y) - camera_list.area.y) / row_height;
			if (row < static_cast<int>(cameras.size()))
				SelectCamera(row);
			return;
		}
		for (const auto& row : rows) {
			if (!row.area.Has(mouse_x, mouse_y) || row.setting >= static_cast<int>(settings.size()))
				continue;
			setting = row.setting;
			// A little next to the slider is also right.
			const Area slider{ row.slider.x - GAP, row.area.y, row.slider.width + 2 * GAP, row.area.height };
			if (!settings[setting].slider) {
				Step(setting, 1);
			} else if (slider.Has(mouse_x, mouse_y)) {
				dragged = setting;
				Drag();
			}
			return;
		}
	}

	void Menu::Wheel(int direction)
	{
		constexpr int ROWS = 3;
		for (auto list : { &camera_list, &setting_list }) {
			// Nothing should start there only because of scrolling.
			const bool scrolls = list == &setting_list && (page == MenuPage::KEYS || page == MenuPage::KINDS || ShowsDemos());
			if (scrolls ? list->area.Has(mouse_x, mouse_y) : list->bar.height > 0 && list->Track().Has(mouse_x, mouse_y)) {
				list->Scroll(list->first - direction * ROWS);
				return;
			}
		}
		if (camera_list.area.Has(mouse_x, mouse_y)) {
			SelectCamera(camera - direction);
			return;
		}
		for (const auto& row : rows)
			if (row.area.Has(mouse_x, mouse_y)) {
				setting = row.setting;
				Step(setting, direction);
				return;
			}
	}

	void Menu::KeyDown(int key, bool shift)
	{
		points = key == K_MOUSE1 || key == K_MWHEELUP || key == K_MWHEELDOWN;
		if (changed_key >= 0) {
			ChangeKey(key);
			return;
		}
		if (typing) {
			if (key == K_ESCAPE) {
				typing = false;
				message.clear();
			} else if (key == K_ENTER || key == K_KP_ENTER) {
				Confirm();
			} else if (key == K_BACKSPACE && !typed.empty()) {
				typed.pop_back();
			} else if (key >= ' ' && key < K_BACKSPACE && key != '"' && key != '\\' && typed.size() < actions.LongestName()) {
				auto letter = static_cast<char>(key);
				if (shift && letter >= 'a' && letter <= 'z')
					letter = static_cast<char>(letter - 'a' + 'A');
				else if (shift && letter == '-')
					letter = '_';
				if (letter != ' ' || !typed.empty())
					typed += letter;
			}
			return;
		}

		if (page == MenuPage::KINDS && key >= '1' && key <= '9' && key - '1' < static_cast<int>(settings.size())) {
			setting = key - '1';
			Step(setting, 1);
			return;
		}
		switch (key) {
		case K_MOUSE1: Click(); return;
		case K_MWHEELUP: Wheel(1); return;
		case K_MWHEELDOWN: Wheel(-1); return;
		case K_UPARROW: case K_KP_UPARROW: SelectSetting(setting - 1); return;
		case K_DOWNARROW: case K_KP_DOWNARROW: SelectSetting(setting + 1); return;
		case K_LEFTARROW: case K_KP_LEFTARROW:
			if (!ShowsDemos() || (!settings.empty() && settings[setting].folder == Setting::Folder::OPEN))
				Step(setting, -1);
			return;
		case K_RIGHTARROW: case K_KP_RIGHTARROW:
			if (!ShowsDemos() || (!settings.empty() && settings[setting].folder == Setting::Folder::CLOSED))
				Step(setting, 1);
			return;
		case K_ENTER: case K_KP_ENTER: Step(setting, 1); return;
		case K_PGUP: case K_KP_PGUP: case K_PGDN: case K_KP_PGDN: {
			const int direction = key == K_PGUP || key == K_KP_PGUP ? -1 : 1;
			if (tab != MenuTab::DEMOS)
				SelectCamera(camera + direction);
			else
				SelectSetting(setting + direction * setting_list.rows);
			return;
		}
		default: break;
		}
		const auto find = [&](MenuTab where) {
			const auto& all = keys[static_cast<int>(where)];
			const auto found = std::find(all.begin(), all.end(), key);
			return found == all.end() ? MenuAction::NONE : ACTIONS[static_cast<int>(where)][found - all.begin()].action;
		};
		auto action = find(tab);
		// Moving cameras in a demo is easier when it can be paused at the same time.
		if (action == MenuAction::NONE && tab == MenuTab::CAMERAS) {
			const auto demo = find(MenuTab::DEMOS);
			if (demo == MenuAction::DEMO_PAUSE || demo == MenuAction::DEMO_BACK || demo == MenuAction::DEMO_FORWARD)
				action = demo;
		}
		if (action != MenuAction::NONE)
			Run(action);
		for (int i = 0; i < TAB_COUNT && action == MenuAction::NONE && !KeyName(key).empty(); ++i)
			if (static_cast<MenuTab>(i) != tab && OpenKeyName(static_cast<MenuTab>(i)) == KeyName(key)) {
				ShowTab(static_cast<MenuTab>(i));
				return;
			}
	}

	void Menu::KeyUp(int key)
	{
		if (key == K_ESCAPE && std::exchange(escape_since, -1) >= 0 && changed_key >= 0) {
			changed_key = -1;
			message.clear();
		}
		if (key != K_MOUSE1)
			return;
		dragged = -1;
		scrolled = nullptr;
		if (std::exchange(seeking, false) && timeline.length > 0)
			message = actions.MoveDemo(PointedTime());
		if (std::exchange(moving, false) && moved) {
			std::ostringstream position;
			position << std::fixed << std::setprecision(3) << panel_x << ' ' << panel_y;
			actions.SetPosition(position.str());
		}
	}

	void Menu::MoveMouse(float x, float y)
	{
		if (mouse_x < 0 || (x == 0 && y == 0))
			return;
		points = true;
		mouse_x = std::min(std::max(mouse_x + x, 0.0f), static_cast<float>(screen_width - 1));
		mouse_y = std::min(std::max(mouse_y + y, 0.0f), static_cast<float>(screen_height - 1));
		if (dragged >= 0)
			Drag();
		if (moving)
			MovePanel();
		if (scrolled)
			MoveBar();
	}

	void Menu::DrawTabs(Canvas& canvas, const Area& area)
	{
		const auto key = KeyName(keys[static_cast<int>(tab)].back());
		const int width = canvas.TextWidth(TabName(MenuTab::CAMERAS)) + canvas.TextWidth(key) + 4 * GAP;
		for (int i = 0; i < TAB_COUNT; ++i) {
			const auto shown = static_cast<MenuTab>(i);
			const bool current = shown == tab;
			tabs[i] = { area.x + i * (width + 4), area.y, width, area.height };
			canvas.Fill(tabs[i], current ? SELECTED : tabs[i].Has(mouse_x, mouse_y) ? HOVER : BUTTON);
			if (current)
				canvas.Fill({ tabs[i].x, tabs[i].y + tabs[i].height - 2, width, 2 }, ACCENT);
			canvas.Text(tabs[i].x + GAP, area.y + 4, TabName(shown), current ? ACCENT : WHITE);
			// The key goes to the next one.
			if (shown == NextTab(tab))
				canvas.Text(tabs[i].x + width - GAP - canvas.TextWidth(key), area.y + 4, key, GRAY);
		}

		const std::string name = tab == MenuTab::CAMERAS ? "cameras" : tab == MenuTab::PATH ? "paths" : "demos";
		const int start = tabs[TAB_COUNT - 1].x + width + 2 * GAP, room = area.x + area.width - start;
		const auto text = Fit(canvas, page == MenuPage::KEYS ? "Keys for " + name
			: page == MenuPage::KINDS ? "Kind of the new camera"
			: page == MenuPage::AUTO ? cameras.empty() ? "Switching to the next camera" : "Switching from \"" + cameras[camera] + "\""
			: page == MenuPage::OPTIONS ? "Options for " + name
			: tab == MenuTab::DEMOS ? "Demos in the folder of the game"
			: cameras.empty() ? "" : (tab == MenuTab::PATH ? "Path of \"" : "Settings of \"") + cameras[camera] + "\"", room);
		canvas.Text(area.x + area.width - canvas.TextWidth(text), area.y + 4, text, GRAY);
	}

	void Menu::DrawBar(Canvas& canvas, List& list)
	{
		list.bar = {};
		if (list.count <= list.rows)
			return;
		const auto& area = list.area;
		const int height = std::min(std::max(area.height * list.rows / list.count, row_height), area.height - 1);
		list.bar = { area.x + area.width - BAR_WIDTH, area.y + (area.height - height) * list.first / (list.count - list.rows), BAR_WIDTH, height };
		canvas.Fill({ list.bar.x, area.y, BAR_WIDTH, area.height }, BUTTON);
		canvas.Fill(list.bar, scrolled == &list || (!scrolled && list.Track().Has(mouse_x, mouse_y)) ? ACCENT : GRAY);
	}

	void Menu::DrawCameras(Canvas& canvas)
	{
		auto& list = camera_list;
		canvas.Fill(list.area, DARK);
		// The selected one can change in many ways, and it should be visible after that.
		if (list.count != static_cast<int>(cameras.size()) || shown_camera != camera)
			list.first = Clamp(list.first, camera - list.rows + 1, camera);
		shown_camera = camera;
		list.count = static_cast<int>(cameras.size());
		list.Scroll(list.first);
		for (int i = list.first; i < list.count && i < list.first + list.rows; ++i) {
			const Area row{ list.area.x, list.area.y + (i - list.first) * row_height, list.area.width, row_height };
			if (i == camera)
				canvas.Fill(row, SELECTED);
			else if (row.Has(mouse_x, mouse_y))
				canvas.Fill(row, BUTTON);
			canvas.Text(row.x + GAP, row.y + 4, Fit(canvas, cameras[i], row.width - 3 * GAP), i == camera ? ACCENT : WHITE);
		}
		DrawBar(canvas, list);
	}

	std::vector<int> Menu::DrawDemo(Canvas& canvas, const Setting& demo, const Area& area, const Color& name, const Color& columns)
	{
		const char* const widest[] = { "c1a4b_longer", "0000:00", "yesterday" };
		constexpr int COUNT = 3;
		std::vector<int> starts(COUNT + 1, area.x);
		int x = area.x + area.width - 2 * GAP;
		for (int i = COUNT - 1; i >= 0; --i) {
			x -= canvas.TextWidth(widest[i]) + GAP;
			starts[i + 1] = x;
			// The number of demos in a folder can be longer.
			if (i < static_cast<int>(demo.columns.size()))
				canvas.Text(x, area.y + 4, Fit(canvas, demo.columns[i], canvas.TextWidth(widest[i])), columns);
		}
		canvas.Text(area.x + GAP, area.y + 4, Fit(canvas, demo.name, x - area.x - 2 * GAP), name);
		return starts;
	}

	void Menu::DrawHeadings(Canvas& canvas, const Area& area)
	{
		Setting heading;
		heading.name = "Demo";
		heading.columns = { "First map", "Length", "Recorded" };
		const auto starts = DrawDemo(canvas, heading, area, GRAY, GRAY);
		const auto order = actions.Order();
		headings.clear();
		for (size_t i = 0; i < starts.size(); ++i) {
			// The names have a gap in front, and the others have it behind them.
			const int start = i == 0 ? area.x : starts[i] - GAP / 2;
			const int end = i + 1 < starts.size() ? starts[i + 1] - GAP / 2 : area.x + area.width;
			headings.push_back({ start, area.y, end - start, area.height });
			const bool sorted = order.column == static_cast<int>(i);
			if (headings.back().Has(mouse_x, mouse_y) && !scrolled && !seeking && !moving)
				canvas.Fill(headings.back(), BUTTON);
			if (!sorted)
				continue;
			const auto& text = i == 0 ? heading.name : heading.columns[i - 1];
			const int x = i == 0 ? area.x + GAP : starts[i];
			canvas.Text(x, area.y + 4, text, ACCENT);
			// An arrow, up for A to Z and the shortest or oldest first.
			const bool up = (order.column == DemoOrder::NAME || order.column == DemoOrder::MAP) != order.reversed;
			constexpr int SIZE = 4;
			const int left = x + canvas.TextWidth(text) + 3, top = area.y + (area.height - SIZE) / 2;
			for (int row = 0; row < SIZE; ++row) {
				const int half = up ? row : SIZE - 1 - row;
				canvas.Fill({ left + SIZE - 1 - half, top + row, 2 * half + 1, 1 }, ACCENT);
			}
		}
	}

	void Menu::DrawSettings(Canvas& canvas)
	{
		auto& list = setting_list;
		canvas.Fill(list.area, DARK);
		rows.clear();
		list.count = static_cast<int>(settings.size());
		if (list.count == 0) {
			list.bar = {};
			DrawWrapped(canvas, list.area.x + GAP, list.area.y + 4, list.area.width - 2 * GAP,
				ShowsDemos() ? "There are no demos in the folder of the game. \"Record demo\" makes one."
				: tab == MenuTab::PATH ? "There's no camera on this map yet. The tab \"Cameras\" adds one."
				: "There's no camera on this map yet. \"New camera\" adds one where you are.", GRAY);
			return;
		}
		if (std::exchange(show_setting, false))
			list.first = Clamp(list.first, setting - list.rows + 1, setting);
		list.Scroll(list.first);
		const int name_width = list.area.width * 2 / 5;
		const int value_width = canvas.TextWidth("0000.00") + GAP;
		for (int i = list.first; i < list.count && i < list.first + list.rows; ++i) {
			const auto& shown = settings[i];
			const Area area{ list.area.x, list.area.y + (i - list.first) * row_height, list.area.width, row_height };
			const bool free = dragged < 0 && !scrolled && !list.Track().Has(mouse_x, mouse_y);
			const bool hover = free ? area.Has(mouse_x, mouse_y) : i == dragged;
			if (i == setting)
				canvas.Fill(area, ShowsDemos() ? SELECTED : BUTTON);
			else if (hover && ShowsDemos())
				canvas.Fill(area, BUTTON);
			if (ShowsDemos()) {
				DrawDemo(canvas, shown, area, i == setting ? ACCENT : WHITE, WHITE);
				rows.push_back({ i, area, {} });
				continue;
			}
			canvas.Text(area.x + GAP, area.y + 4, Fit(canvas, shown.name, name_width - 2 * GAP), i == setting ? ACCENT : WHITE);
			const Area whole{ area.x + name_width, area.y + 2, area.width - name_width - 2 * GAP, area.height - 4 };
			Area slider{ whole.x, area.y + area.height / 2 - 2, whole.width - value_width, 4 };
			if (shown.slider) {
				const float part = std::min(std::max((shown.value - shown.min) / (shown.max - shown.min), 0.0f), 1.0f);
				const int filled = static_cast<int>(part * (slider.width - 1));
				canvas.Fill(slider, { 1, 1, 1, 0.2f });
				canvas.Fill({ slider.x, slider.y, filled, slider.height }, ACCENT);
				canvas.Fill({ slider.x + filled - 3, area.y + 5, 7, area.height - 10 }, hover ? ACCENT : WHITE);
				canvas.Text(whole.x + whole.width - canvas.TextWidth(shown.text), area.y + 4, shown.text, WHITE);
			} else {
				canvas.Fill(whole, hover ? HOVER : BUTTON);
				const auto text = Fit(canvas, shown.text, whole.width - GAP);
				canvas.Text(whole.x + (whole.width - canvas.TextWidth(text)) / 2, area.y + 4, text, WHITE);
			}
			rows.push_back({ i, area, slider });
		}
		DrawBar(canvas, list);
	}

	void Menu::DrawButtons(Canvas& canvas, Area area)
	{
		buttons.clear();
		const auto& all = ACTIONS[static_cast<int>(tab)];
		const int width = (area.width - (COLUMNS - 1) * 4) / COLUMNS;
		for (int i = 0; i < COLUMNS * ButtonRows(tab); ++i) {
			const auto& info = all[i];
			if (info.action == MenuAction::NONE)
				continue;
			const Area place{ area.x + i % COLUMNS * (width + 4), area.y + i / COLUMNS * (row_height + 4), width, row_height };
			auto text = actions.Text(info.action);
			if (info.action == MenuAction::PAGE && page != MenuPage::MAIN)
				text = page == MenuPage::OPTIONS ? "Keys" : TabName(tab);
			if (page == MenuPage::AUTO && info.action == MenuAction::AUTO)
				text = "Camera settings";
			if (page == MenuPage::KINDS && info.action == MenuAction::ADD)
				text = "Add this kind";
			if (page == MenuPage::KINDS && info.action == MenuAction::REMOVE)
				text = "Remove kind";
			if (info.action == MenuAction::PLAY && Enabled(info.action) && settings[setting].folder != Setting::Folder::NO)
				text = settings[setting].folder == Setting::Folder::OPEN ? "Close folder" : "Open folder";
			// From the selected demo on.
			if (info.action == MenuAction::PLAY_FOLDER && text.empty() && Enabled(info.action) && settings[setting].folder == Setting::Folder::NO)
				text = "Play from here";
			if (text.empty())
				text = info.text;
			const auto key = info.action == MenuAction::CLOSE ? "ESC" : KeyName(keys[static_cast<int>(tab)][i]);
			const bool enabled = Enabled(info.action) && !Typing();
			canvas.Fill(place, enabled && place.Has(mouse_x, mouse_y) && dragged < 0 && !scrolled ? HOVER : BUTTON);
			const int y = place.y + (place.height - canvas.line) / 2;
			canvas.Text(place.x + GAP, y, Fit(canvas, text, place.width - 3 * GAP - canvas.TextWidth(key)), enabled ? WHITE : DISABLED);
			canvas.Text(place.x + place.width - GAP - canvas.TextWidth(key), y, key, enabled ? GRAY : DISABLED);
			buttons.push_back({ info.action, place });
		}
	}

	double Menu::PointedTime() const
	{
		const float part = (mouse_x - timeline_track.x) / std::max(timeline_track.width - 1, 1);
		return std::min(std::max(part, 0.0f), 1.0f) * timeline.length;
	}

	void Menu::DrawTimeline(Canvas& canvas, const Area& area)
	{
		timeline = actions.DemoTimeline();
		timeline_area = area;
		const bool known = timeline.length > 0;
		seeking = seeking && known;
		const int time_width = canvas.TextWidth("000:00") + GAP;
		timeline_track = { area.x + time_width, area.y, area.width - 2 * time_width, area.height };
		const Area line{ timeline_track.x, area.y + area.height / 2 - 3, timeline_track.width, 6 };
		canvas.Fill(line, known ? Color{ 1, 1, 1, 0.2f } : BUTTON);
		if (!known)
			return;

		const auto place = [&](double time) { return static_cast<int>(std::min(std::max(time / timeline.length, 0.0), 1.0) * (line.width - 1)); };
		const double pointed = PointedTime();
		const double position = seeking ? pointed : timeline.position;
		const bool hover = seeking || (area.Has(mouse_x, mouse_y) && dragged < 0 && !scrolled && !moving);
		canvas.Fill({ line.x, line.y, place(position), line.height }, ACCENT);
		// Where the levels start.
		for (size_t i = 1; i < timeline.levels.size(); ++i)
			canvas.Fill({ line.x + place(timeline.levels[i].start), line.y - 3, 2, line.height + 6 }, WHITE);
		canvas.Fill({ line.x + place(position) - 3, area.y + 4, 7, area.height - 8 }, hover ? ACCENT : WHITE);
		canvas.Text(area.x + GAP, area.y + 4, TimeText(position), WHITE);
		const auto length = TimeText(timeline.length);
		canvas.Text(area.x + area.width - GAP - canvas.TextWidth(length), area.y + 4, length, GRAY);
		if (!hover)
			return;

		auto text = TimeText(pointed);
		const auto level = std::find_if(timeline.levels.rbegin(), timeline.levels.rend(), [&](const Timeline::Level& level) { return level.start <= pointed; });
		if (level != timeline.levels.rend())
			text += "  " + level->map;
		const int width = canvas.TextWidth(text) + 2 * GAP;
		const int x = Clamp(line.x + place(pointed) - width / 2, area.x, area.x + area.width - width);
		canvas.Fill({ x, area.y - area.height, width, area.height }, { 0.05f, 0.05f, 0.06f });
		canvas.Fill({ x, area.y - area.height, width, area.height }, SELECTED);
		canvas.Text(x + GAP, area.y - area.height + 4, text, WHITE);
	}

	void Menu::DrawPointer(Canvas& canvas)
	{
		const int x = static_cast<int>(mouse_x), y = static_cast<int>(mouse_y);
		constexpr int SIZE = 14;
		for (int i = 0; i < SIZE; ++i)
			canvas.Fill({ x - 1, y + i - 1, i * 3 / 4 + 4, 3 }, { 0, 0, 0 });
		for (int i = 0; i < SIZE; ++i)
			canvas.Fill({ x, y + i, i * 3 / 4 + 1, 1 }, WHITE);
	}

	void Menu::Draw(Canvas& canvas, const Area* picture)
	{
		if (!open)
			return;
		if (escape_since >= 0 && changed_key >= 0 && actions.Time() - escape_since >= HOLD_SECONDS)
			RemoveKey();
		Refresh();
		screen_width = canvas.width;
		screen_height = canvas.height;

		const int line = canvas.line;
		row_height = line + 8;
		// The widest button text with its key, in any font.
		const int button = canvas.TextWidth("Unlock camera ") + canvas.TextWidth("DEL") + 3 * GAP;
		const int width = std::min(std::max(canvas.width / 2, COLUMNS * (button + 4) + 2 * GAP), canvas.width - 2 * GAP);
		const int header = row_height + 2 * GAP;
		const auto footer = [&](MenuTab tab) { return GAP + ButtonRows(tab) * (row_height + 4) + GAP + 2 * line + GAP; };
		// All tabs have the same size, so the ones with fewer buttons have more room for their lists.
		const int camera_rows = Clamp((canvas.height - 2 * GAP - header - footer(MenuTab::CAMERAS)) / row_height, 1, MOST_ROWS);
		const int height = header + camera_rows * row_height + footer(MenuTab::CAMERAS);

		panel = { (canvas.width - width) / 2, (canvas.height - height) / 2, width, height };
		if (picture && picture->width < canvas.width) {
			const bool left = picture->x + picture->width / 2 < canvas.width / 2;
			panel.x = left ? canvas.width - width - GAP : GAP;
			const bool overlap = left ? picture->x + picture->width > panel.x : picture->x < panel.x + width;
			if (overlap)
				panel.y = picture->y + picture->height / 2 < canvas.height / 2 ? canvas.height - height - GAP : GAP;
		}
		if (moved) {
			panel.x = static_cast<int>(std::min(std::max(panel_x, 0.0f), 1.0f) * (canvas.width - width));
			panel.y = static_cast<int>(std::min(std::max(panel_y, 0.0f), 1.0f) * (canvas.height - height));
		}
		title = { panel.x, panel.y, width, header };
		if (mouse_x < 0) {
			mouse_x = panel.x + panel.width / 2.0f;
			mouse_y = panel.y + panel.height / 2.0f;
		}

		canvas.Fill(panel, BACKGROUND);
		if (moving || title.Has(mouse_x, mouse_y))
			canvas.Fill(title, BUTTON);
		canvas.Fill({ panel.x, panel.y, panel.width, 2 }, ACCENT);
		const int left = panel.x + GAP, inside = width - 2 * GAP;
		const int buttons_y = panel.y + height - footer(tab) + GAP;
		DrawTabs(canvas, { left, panel.y + GAP, inside, row_height });

		Area list{ left, panel.y + header, inside, buttons_y - GAP - panel.y - header };
		if (tab != MenuTab::DEMOS) {
			const int list_width = inside * 3 / 10;
			camera_list.rows = list.height / row_height;
			camera_list.area = { left, list.y, list_width, camera_list.rows * row_height };
			DrawCameras(canvas);
			list.x += list_width + GAP;
			list.width -= list_width + GAP;
		} else {
			camera_list.area = camera_list.bar = {};
		}
		if (ShowsDemos()) {
			DrawHeadings(canvas, { list.x, list.y, list.width, row_height });
			list.y += row_height;
			// The timeline is below the list.
			list.height -= 2 * row_height + GAP;
		} else {
			timeline = {};
			headings.clear();
		}
		setting_list.rows = list.height / row_height;
		setting_list.area = { list.x, list.y, list.width, setting_list.rows * row_height };
		DrawSettings(canvas);
		if (ShowsDemos())
			DrawTimeline(canvas, { left, buttons_y - GAP - row_height, inside, row_height });
		DrawButtons(canvas, { left, buttons_y, inside, ButtonRows(tab) * (row_height + 4) });

		const int bottom = panel.y + height - 2 * line - GAP;
		if (typing) {
			const std::string label = "New name: ";
			canvas.Text(left, bottom, label, WHITE);
			canvas.Text(left + canvas.TextWidth(label), bottom, typed + "_", ACCENT);
			canvas.Text(left, bottom + line, !message.empty() ? message
				: naming_kind ? "Enter saves it as a kind, and Esc cancels." : "Enter renames it, and Esc cancels.", GRAY);
		} else {
			// The setting under the pointer, or otherwise the selected one.
			const auto over = std::find_if(rows.begin(), rows.end(), [&](const Row& row) { return points && row.area.Has(mouse_x, mouse_y); });
			const int shown = dragged >= 0 ? dragged : over != rows.end() ? over->setting : setting;
			const bool help = message.empty() && shown < static_cast<int>(settings.size());
			DrawWrapped(canvas, left, bottom, inside, help ? settings[shown].help : message, help ? GRAY : WHITE);
		}
		DrawPointer(canvas);
	}
}
