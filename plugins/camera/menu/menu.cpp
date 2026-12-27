#include "menu.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <iomanip>
#include <iterator>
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
		const Color BACKGROUND{ 0.05f, 0.05f, 0.06f };
		const Color DARK{ 0, 0, 0, 0.5f };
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

		// These work on every tab, and their buttons are always in the same place.
		const std::vector<ActionInfo> COMMON_ACTIONS = {
			{ MenuAction::CONTROL, "Fly it", "fly", 'f' },
			{ MenuAction::SWITCH, "Switch view", "view", 'c' },
			{ MenuAction::NEXT, "Next camera", "next", 'x' },
			{ MenuAction::RECORD, "Record video", "record", 'v' },
			{ MenuAction::DEMO_PAUSE, "Pause", "demo_pause", K_SPACE },
			{ MenuAction::DEMO_BACK, "Back", "demo_back", ',' },
			{ MenuAction::DEMO_FORWARD, "Forward", "demo_forward", '.' },
			{ MenuAction::HIDE_HUD, "Hide HUD", "hud", 'u' },
			// These have no button.
			{ MenuAction::OPTIONS, "Options", "options", 'o' },
			{ MenuAction::TAB, "Next tab", "tab", K_TAB },
			{ MenuAction::SEARCH, "Search", "search", 'i' },
			{ MenuAction::DETACH, "Detach buttons", "detach", 0 },
			{ MenuAction::POINTER, "Hold for pointer", "pointer", 0 },
			{ MenuAction::CLOSE, "Close", "", K_ESCAPE },
		};

		// An action that's on more than one tab has the same name there, so it has the same key.
		const std::vector<ActionInfo> TAB_ACTIONS[TAB_COUNT] = {
			{
				{ MenuAction::ADD, "New camera", "add", 'n' },
				{ MenuAction::PLACE, "Move it here", "place", 'p' },
				{ MenuAction::TURN, "Turn with mouse", "turn", 't' },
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
				{ MenuAction::SETTINGS, "Camera settings", "", 0 },
				{ MenuAction::SCROLL, "Hold it and scroll", "scroll", K_ALT },
			},
			{
				{ MenuAction::PATH_ADD, "New point", "path_add", K_INS },
				{ MenuAction::PATH_SET, "Move point", "path_set", K_HOME },
				{ MenuAction::PATH_REMOVE, "Remove point", "path_remove", 'z' },
				{ MenuAction::PATH_PLAY, "Play path", "path_play", 'g' },
				{ MenuAction::PATH_CLEAR, "Remove path", "path_clear", 0 },
				{ MenuAction::SAVE_ALL, "Save all", "save", 's' },
			},
			{
				{ MenuAction::PLAY, "Play", "", K_ENTER },
				{ MenuAction::PLAY_FOLDER, "Play folder", "play_folder", 'g' },
				{ MenuAction::PREVIOUS_DEMO, "Previous", "previous_demo", 'q' },
				{ MenuAction::NEXT_DEMO, "Next", "next_demo", 'e' },
				{ MenuAction::RECORD_DEMO, "Record demo", "record_demo", 'b' },
				{ MenuAction::WHOLE_LEVEL, "Whole level", "whole_level", 'w' },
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
			Together(TAB_ACTIONS[0]), Together(TAB_ACTIONS[1]), Together(TAB_ACTIONS[2]), Together(TAB_ACTIONS[3]),
		};

		const std::vector<MenuAction> COMMON_BUTTONS = {
			MenuAction::CONTROL, MenuAction::SWITCH, MenuAction::NEXT, MenuAction::RECORD,
			MenuAction::DEMO_PAUSE, MenuAction::DEMO_BACK, MenuAction::DEMO_FORWARD, MenuAction::HIDE_HUD,
		};

		std::vector<MenuAction> OwnButtons(MenuTab tab, MenuPage page)
		{
			switch (tab) {
			case MenuTab::CAMERAS:
				if (page == MenuPage::KINDS)
					return { MenuAction::ADD, MenuAction::REMOVE, MenuAction::SETTINGS };
				if (page == MenuPage::AUTO)
					return { MenuAction::SETTINGS, MenuAction::MOMENT, MenuAction::DEFAULTS, MenuAction::MAKE_DEFAULT };
				return { MenuAction::ADD, MenuAction::PLACE, MenuAction::TURN, MenuAction::AUTO,
					MenuAction::RENAME, MenuAction::REMOVE, MenuAction::LOCK, MenuAction::PICTURE,
					MenuAction::SAVE_ALL, MenuAction::LOAD_ALL, MenuAction::DEFAULTS, MenuAction::MAKE_DEFAULT };
			case MenuTab::PATH:
				return { MenuAction::PATH_ADD, MenuAction::PATH_SET, MenuAction::PATH_REMOVE, MenuAction::PATH_PLAY,
					MenuAction::PATH_CLEAR, MenuAction::SAVE_ALL };
			case MenuTab::DEMOS:
				return { MenuAction::PLAY, MenuAction::PLAY_FOLDER, MenuAction::PREVIOUS_DEMO, MenuAction::NEXT_DEMO,
					MenuAction::RECORD_DEMO, MenuAction::WHOLE_LEVEL };
			default:
				return {};
			}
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
				|| action == MenuAction::DEMO_BACK || action == MenuAction::DEMO_FORWARD;
		}

		int ButtonRows(const std::vector<MenuAction>& buttons)
		{
			return (static_cast<int>(buttons.size()) + COLUMNS - 1) / COLUMNS;
		}

		// The tab for options, in the same order as the pages.
		const char* const OPTION_PAGES[] = { "Cameras", "New cameras", "Path", "Demos", "Menu", "Keys" };
		constexpr int OPTION_PAGE_COUNT = static_cast<int>(std::size(OPTION_PAGES));

		const char* TabName(MenuTab tab)
		{
			static const char* const NAMES[TAB_COUNT] = { "Cameras", "Path", "Demos", "Options" };
			return NAMES[static_cast<int>(tab)];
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

		std::string Lower(std::string text)
		{
			for (auto& letter : text)
				letter = static_cast<char>(std::tolower(static_cast<unsigned char>(letter)));
			return text;
		}

		// What a key adds to a typed text, or 0.
		char Letter(int key, bool shift)
		{
			if (key < ' ' || key >= K_BACKSPACE || key == '"' || key == '\\')
				return 0;
			const auto letter = static_cast<char>(key);
			if (shift && letter >= 'a' && letter <= 'z')
				return static_cast<char>(letter - 'a' + 'A');
			return shift && letter == '-' ? '_' : letter;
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

		Color SeeThrough(Color color, float transparency)
		{
			color.a *= 1 - transparency;
			return color;
		}

		// Two numbers from 0 to 1.
		bool ReadPosition(const std::string& text, float& x, float& y)
		{
			std::istringstream stream(text);
			float new_x, new_y;
			if (!(stream >> new_x >> new_y))
				return false;
			x = new_x;
			y = new_y;
			return true;
		}

		std::string PositionText(float x, float y)
		{
			std::ostringstream text;
			text << std::fixed << std::setprecision(3) << x << ' ' << y;
			return text.str();
		}

		// The place as a part of the room on the screen.
		float Part(float place, int room)
		{
			return room > 0 ? std::min(std::max(place / room, 0.0f), 1.0f) : 0;
		}

		int Place(float part, int room)
		{
			return static_cast<int>(std::min(std::max(part, 0.0f), 1.0f) * room);
		}

		bool Overlap(const Area& a, const Area& b)
		{
			return a.x < b.x + b.width && b.x < a.x + a.width && a.y < b.y + b.height && b.y < a.y + a.height;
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

	bool IsFixed(int key)
	{
		const int fixed[] = { K_ESCAPE, K_ENTER, K_KP_ENTER, K_MOUSE1, K_MWHEELUP, K_MWHEELDOWN, K_UPARROW, K_DOWNARROW, K_LEFTARROW,
			K_RIGHTARROW, K_KP_UPARROW, K_KP_DOWNARROW, K_KP_LEFTARROW, K_KP_RIGHTARROW, K_PGUP, K_PGDN, K_KP_PGUP, K_KP_PGDN };
		return std::find(std::begin(fixed), std::end(fixed), key) != std::end(fixed);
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
		ShowPage(tab == MenuTab::OPTIONS ? options_page : MenuPage::MAIN);
	}

	void Menu::Close()
	{
		if (open && page == MenuPage::MAIN)
			left_at[static_cast<int>(tab)] = { setting, setting_list.first };
		open = false;
		typing = opened_for_adding = false;
		EndSearch();
		marked = MenuAction::NONE;
		changed_key = -1;
		escape_since = -1;
		dragged = -1;
		moving = moving_buttons = seeking = on_field = false;
		scrolled = nullptr;
		// The detached buttons are the normal ones again.
		if (tab != MenuTab::OPTIONS)
			page = MenuPage::MAIN;
	}

	void Menu::ShowPage(MenuPage new_page)
	{
		if (page == MenuPage::MAIN)
			left_at[static_cast<int>(tab)] = { setting, setting_list.first };
		page = new_page;
		if (tab == MenuTab::OPTIONS)
			options_page = page;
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
		if (tab == new_tab && (page == MenuPage::MAIN || tab == MenuTab::OPTIONS))
			return;
		if (tab != MenuTab::OPTIONS)
			tab_before_options = tab;
		if (page == MenuPage::MAIN)
			left_at[static_cast<int>(tab)] = { setting, setting_list.first };
		tab = new_tab;
		page = MenuPage::KEYS;
		typing = false;
		EndSearch();
		marked = MenuAction::NONE;
		changed_key = -1;
		escape_since = -1;
		message.clear();
		ShowPage(tab == MenuTab::OPTIONS ? options_page : MenuPage::MAIN);
	}

	std::vector<std::string> Menu::Names() const
	{
		if (tab == MenuTab::OPTIONS)
			return { std::begin(OPTION_PAGES), std::end(OPTION_PAGES) };
		return tab == MenuTab::DEMOS ? std::vector<std::string>() : cameras;
	}

	int Menu::SelectedName() const
	{
		return tab == MenuTab::OPTIONS ? static_cast<int>(page) - static_cast<int>(MenuPage::CAMERA_OPTIONS) : camera;
	}

	void Menu::SelectName(int name)
	{
		if (tab != MenuTab::OPTIONS) {
			SelectCamera(name);
			return;
		}
		name = Clamp(name, 0, OPTION_PAGE_COUNT - 1);
		if (name == SelectedName())
			return;
		message.clear();
		ShowPage(static_cast<MenuPage>(static_cast<int>(MenuPage::CAMERA_OPTIONS) + name));
	}

	void Menu::OpenFor(MenuAction action)
	{
		if (action != MenuAction::SEARCH)
			ShowTab(action >= MenuAction::PLAY ? MenuTab::DEMOS : MenuTab::CAMERAS);
		opened_for_adding = action == MenuAction::ADD;
		// The player has to choose a demo first.
		if (action != MenuAction::PLAY && action != MenuAction::PLAY_FOLDER)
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
		if (demo && OnlyInDemo(find(MenuTab::DEMOS)))
			return find(MenuTab::DEMOS);
		// If more than one tab has this key, the first one counts.
		for (const auto where : { MenuTab::CAMERAS, MenuTab::PATH, MenuTab::DEMOS }) {
			const auto action = find(where);
			switch (action) {
			case MenuAction::NONE:
			case MenuAction::PREVIOUS_DEMO:
			case MenuAction::NEXT_DEMO:
			case MenuAction::DEMO_PAUSE:
			case MenuAction::DEMO_BACK:
			case MenuAction::DEMO_FORWARD:
				break;
			case MenuAction::RECORD_DEMO:
				if (!demo)
					return action;
				break;
			// These need the menu.
			case MenuAction::PLAY:
			case MenuAction::PLAY_FOLDER:
			case MenuAction::WHOLE_LEVEL:
			case MenuAction::CLOSE:
			case MenuAction::TAB:
			case MenuAction::SCROLL:
			case MenuAction::POINTER:
				return MenuAction::NONE;
			default:
				return action;
			}
		}
		return MenuAction::NONE;
	}

	bool Menu::IsScrollKey(int key)
	{
		ReadKeys();
		return Key(MenuTab::CAMERAS, MenuAction::SCROLL) == key;
	}

	bool Menu::IsPointerKey(int key)
	{
		ReadKeys();
		return PointerKey() == key;
	}

	bool Menu::HasPointerKey()
	{
		ReadKeys();
		return PointerKey() != 0;
	}

	MenuAction Menu::FindAction(int key) const
	{
		for (const auto where : { tab, detached ? ButtonTab() : tab }) {
			const auto& all = keys[static_cast<int>(where)];
			const auto found = std::find(all.begin(), all.end(), key);
			if (found != all.end())
				return ACTIONS[static_cast<int>(where)][found - all.begin()].action;
		}
		return MenuAction::NONE;
	}

	bool Menu::Uses(int key)
	{
		if (IsFixed(key) || (page == MenuPage::KINDS && key >= '1' && key <= '9'))
			return true;
		ReadKeys();
		const auto action = FindAction(key);
		return action != MenuAction::SCROLL && Enabled(action);
	}

	int Menu::Key(MenuTab where, MenuAction action) const
	{
		const auto& all = ACTIONS[static_cast<int>(where)];
		const auto found = std::find_if(all.begin(), all.end(), [&](const ActionInfo& info) { return info.action == action; });
		return found == all.end() ? 0 : keys[static_cast<int>(where)][found - all.begin()];
	}

	bool Menu::Detached()
	{
		ReadButtonsPosition();
		return detached;
	}

	void Menu::ReadButtonsPosition()
	{
		if (!moving_buttons)
			detached = ReadPosition(actions.ButtonsPosition(), buttons_x, buttons_y);
	}

	std::string Menu::Detach()
	{
		if (Detached()) {
			actions.SetButtonsPosition("");
			detached = moving_buttons = false;
			return "The buttons are in the menu again.";
		}
		if (buttons_x < 0) {
			buttons_x = 0.5f;
			buttons_y = open && panel.y + panel.height / 2 > screen_height / 2 ? 0.0f : 1.0f;
		}
		actions.SetButtonsPosition(PositionText(buttons_x, buttons_y));
		detached = true;
		ReadKeys();
		const auto key = KeyName(PointerKey());
		return "The buttons stay on the screen now. " + (key.empty()
			? "To click them in the game, choose a key for \"Hold for pointer\" in the options."
			: "Hold " + key + " to use them.");
	}

	MenuAction Menu::DetachedAction(int key, bool demo)
	{
		ReadKeys();
		auto shown = OwnButtons(ButtonTab(), MenuPage::MAIN);
		shown.insert(shown.end(), COMMON_BUTTONS.begin(), COMMON_BUTTONS.end());
		shown.push_back(MenuAction::DETACH);
		if (PointerKey())
			shown.push_back(MenuAction::SEARCH);
		for (const auto action : shown)
			if (Key(ButtonTab(), action) == key && (demo ? action != MenuAction::RECORD_DEMO : !OnlyInDemo(action)))
				return action;
		return MenuAction::NONE;
	}

	void Menu::Point(bool on)
	{
		if (!on)
			KeyUp(K_MOUSE1);
		if (on && !pointing && !open && !buttons_area.Has(mouse_x, mouse_y)) {
			mouse_x = buttons_area.x + buttons_area.width / 2.0f;
			mouse_y = buttons_area.y + buttons_area.height / 2.0f;
		}
		pointing = on;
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
		const auto row = key_rows[changed_key];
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
		if (row.what == KeyRow::OPEN) {
			if (std::any_of(std::begin(keys), std::end(keys), [&](const auto& used) { return std::find(used.begin(), used.end(), key) != used.end(); })) {
				message = name + " is already used in the menu.";
				return;
			}
			const auto other = OpensTab(name);
			if (!other.empty() && OpenKeyName(row.tab) != name) {
				message = name + " already opens the menu with the tab \"" + other + "\".";
				return;
			}
			actions.SetOpenKey(row.tab, name);
			message = name + " opens and closes the menu now. What it did before is replaced.";
			return;
		}
		if (!OpensTab(name).empty()) {
			message = name + " already opens and closes the menu.";
			return;
		}
		const auto& changed = ACTIONS[static_cast<int>(row.tab)][row.action];
		const auto without = SetKey(changed.name, keys[static_cast<int>(row.tab)][row.action], key);
		message = changed.action == MenuAction::POINTER ? "Hold " + name + " to use the menu now. The game has your mouse and keys before that."
			: "\"" + std::string(changed.text) + "\" is on " + name + " now." + (without.empty() ? "" : " \"" + without + "\" has no key anymore.");
		Refresh();
	}

	void Menu::RemoveKey()
	{
		const auto row = key_rows[std::exchange(changed_key, -1)];
		escape_since = -1;
		if (row.what == KeyRow::OPEN) {
			actions.SetOpenKey(row.tab, "");
			message = "No key opens this now. You can still open it with a command, or choose a key here.";
		} else {
			const auto& changed = ACTIONS[static_cast<int>(row.tab)][row.action];
			SetKey(changed.name, keys[static_cast<int>(row.tab)][row.action], 0);
			message = "\"" + std::string(changed.text) + "\" has no key now.";
			if (changed.action == MenuAction::POINTER)
				message += " The open menu always has your mouse and keys.";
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

	void Menu::AddKeyRows(std::vector<Setting>& settings, std::vector<KeyRow>& key_rows)
	{
		settings.clear();
		key_rows.clear();
		const auto add = [&](const std::string& name, const std::string& text, const KeyRow& what) {
			Setting row;
			row.name = name;
			row.text = static_cast<int>(settings.size()) == changed_key ? escape_since < 0 ? "Press a key" : "Keep holding Esc" : text.empty() ? "None" : text;
			row.slider = false;
			row.heading = what.what == KeyRow::HEADING;
			settings.push_back(row);
			key_rows.push_back(what);
		};
		add("These keys work", actions.KeysInGame() ? "In the menu and the game" : "Only in the menu", { KeyRow::IN_GAME, tab, 0 });
		for (const auto opened : { MenuTab::CAMERAS, MenuTab::PATH, MenuTab::DEMOS, MenuTab::OPTIONS })
			add(std::string("Open the tab ") + TabName(opened), OpenKeyName(opened), { KeyRow::OPEN, opened, 0 });

		const auto add_actions = [&](const std::string& heading, MenuTab where, const std::vector<ActionInfo>& some) {
			add(heading, "", { KeyRow::HEADING, where, 0 });
			const auto& all = ACTIONS[static_cast<int>(where)];
			for (const auto& info : some) {
				// The ones that are on two tabs are only here once.
				const bool there = std::any_of(key_rows.begin(), key_rows.end(), [&](const KeyRow& row) {
					return row.what == KeyRow::ACTION && ACTIONS[static_cast<int>(row.tab)][row.action].action == info.action;
				});
				if (!*info.name || there)
					continue;
				const auto found = std::find_if(all.begin(), all.end(), [&](const ActionInfo& other) { return other.action == info.action; });
				const int index = static_cast<int>(found - all.begin());
				const bool for_demo = info.action == MenuAction::DEMO_PAUSE || info.action == MenuAction::DEMO_BACK || info.action == MenuAction::DEMO_FORWARD;
				add((for_demo ? "Demo: " : "") + std::string(info.text), KeyName(keys[static_cast<int>(where)][index]), { KeyRow::ACTION, where, index });
			}
		};
		add_actions("On every tab", MenuTab::CAMERAS, COMMON_ACTIONS);
		for (const auto where : { MenuTab::CAMERAS, MenuTab::PATH, MenuTab::DEMOS })
			add_actions(TabName(where), where, TAB_ACTIONS[static_cast<int>(where)]);
		add("All keys of the menu", "Back to normal", { KeyRow::RESET, tab, 0 });
	}

	// Commands can also change everything while the menu is open.
	void Menu::Refresh()
	{
		cameras = actions.Cameras();
		camera = actions.Selected();
		if (!moving)
			moved = ReadPosition(actions.Position(), panel_x, panel_y);
		ReadButtonsPosition();
		ReadKeys();
		if (page == MenuPage::KEYS) {
			AddKeyRows(settings, key_rows);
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
		case MenuAction::OPTIONS:
		case MenuAction::SETTINGS:
		case MenuAction::CLOSE:
			return true;
		case MenuAction::SCROLL:
		case MenuAction::DETACH:
		case MenuAction::POINTER:
		case MenuAction::SEARCH:
			return true;
		case MenuAction::REMOVE:
			return page == MenuPage::KINDS || actions.Enabled(action);
		case MenuAction::PLAY:
			return !ShowsDemos() || !settings.empty();
		case MenuAction::PLAY_FOLDER:
			return !ShowsDemos() || !settings.empty() || actions.Enabled(action);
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
		// With detached buttons, the tab for options can be open.
		if (tab == MenuTab::OPTIONS && NeedsMenu(action) && !(action == MenuAction::PLAY_FOLDER && actions.Enabled(action))) {
			OpenFor(action);
			return;
		}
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
		case MenuAction::POINTER:
			message = "Hold this key to use the menu.";
			break;
		case MenuAction::DETACH:
			message = Detach();
			break;
		case MenuAction::SEARCH:
			searching = true;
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
		case MenuAction::OPTIONS:
			ShowTab(tab == MenuTab::OPTIONS ? tab_before_options : MenuTab::OPTIONS);
			break;
		case MenuAction::SETTINGS:
			ShowPage(MenuPage::MAIN);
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
		const int last = static_cast<int>(settings.size()) - 1, direction = new_setting < setting ? -1 : 1;
		setting = Clamp(new_setting, 0, last);
		// There's always something before and after a heading.
		while (setting > 0 && setting < last && settings[setting].heading)
			setting += direction;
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
		if (settings[index].heading)
			return;
		const auto key_row = page == MenuPage::KEYS ? key_rows[index].what : KeyRow::HEADING;
		if (key_row == KeyRow::IN_GAME) {
			actions.SetKeysInGame(!actions.KeysInGame());
			message = actions.KeysInGame() ? "The keys also work while the menu is closed now. Keys for moving and shooting stay as they are."
				: "The keys only work in the menu now, and do what they did before in the game.";
			Refresh();
			return;
		}
		if (key_row == KeyRow::RESET) {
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
		panel_x = Part(mouse_x - hold_x, screen_width - panel.width);
		panel_y = Part(mouse_y - hold_y, screen_height - panel.height);
		moved = true;
	}

	void Menu::MoveButtons()
	{
		buttons_x = Part(mouse_x - hold_x, screen_width - buttons_area.width);
		buttons_y = Part(mouse_y - hold_y, screen_height - buttons_area.height);
	}

	void Menu::MoveBar()
	{
		auto& list = *scrolled;
		const int room = list.area.height - list.bar.height;
		if (room > 0)
			list.Scroll(static_cast<int>(std::lround((mouse_y - hold_y - list.area.y) / room * (list.count - list.rows))));
	}

	bool Menu::ClickDetached()
	{
		if (!detached || !buttons_area.Has(mouse_x, mouse_y))
			return false;
		const auto run = [&](MenuAction action) {
			if (open)
				Run(action);
			else if (Enabled(action))
				actions.RunInGame(action);
		};
		if (detach.Has(mouse_x, mouse_y)) {
			run(MenuAction::DETACH);
			return true;
		}
		for (int i = 0; i < TAB_COUNT; ++i)
			if (button_tabs[i].Has(mouse_x, mouse_y)) {
				ShowTab(static_cast<MenuTab>(i));
				return true;
			}
		for (const auto& button : buttons)
			if (button.area.Has(mouse_x, mouse_y)) {
				run(button.action);
				return true;
			}
		moving_buttons = true;
		hold_x = mouse_x - buttons_area.x;
		hold_y = mouse_y - buttons_area.y;
		return true;
	}

	void Menu::Click()
	{
		if (ClickDetached())
			return;
		if (!detached && detach.Has(mouse_x, mouse_y)) {
			Run(MenuAction::DETACH);
			return;
		}
		if (close.Has(mouse_x, mouse_y)) {
			Close();
			return;
		}
		for (int i = 0; i < TAB_COUNT; ++i) {
			if (tabs[i].Has(mouse_x, mouse_y)) {
				ShowTab(static_cast<MenuTab>(i));
				return;
			}
		}
		if (title.Has(mouse_x, mouse_y)) {
			on_field = search_area.Has(mouse_x, mouse_y);
			field_x = mouse_x;
			field_y = mouse_y;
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
		for (auto list : { &name_list, &setting_list }) {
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
		if (name_list.area.Has(mouse_x, mouse_y)) {
			const int row = name_list.first + (static_cast<int>(mouse_y) - name_list.area.y) / row_height;
			if (row < static_cast<int>(Names().size()))
				SelectName(row);
			return;
		}
		for (const auto& row : rows) {
			if (!row.area.Has(mouse_x, mouse_y) || row.setting >= static_cast<int>(settings.size()))
				continue;
			if (settings[row.setting].heading)
				return;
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
		if (detached && buttons_area.Has(mouse_x, mouse_y))
			return;
		constexpr int ROWS = 3;
		for (auto list : { &name_list, &setting_list }) {
			// Nothing should start there only because of scrolling.
			const bool scrolls = list == &setting_list && (page == MenuPage::KEYS || page == MenuPage::KINDS || ShowsDemos());
			if (scrolls ? list->area.Has(mouse_x, mouse_y) : list->bar.height > 0 && list->Track().Has(mouse_x, mouse_y)) {
				list->Scroll(list->first - direction * ROWS);
				return;
			}
		}
		if (name_list.area.Has(mouse_x, mouse_y)) {
			SelectName(SelectedName() - direction);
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
		if (!open) {
			if (Active() && key == K_MOUSE1)
				ClickDetached();
			return;
		}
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
			} else if (const char letter = typed.size() < actions.LongestName() ? Letter(key, shift) : 0) {
				if (letter != ' ' || !typed.empty())
					typed += letter;
			}
			return;
		}

		if (searching) {
			SearchKey(key, shift);
			return;
		}
		marked = MenuAction::NONE;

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
				SelectName(SelectedName() + direction);
			else
				SelectSetting(setting + direction * setting_list.rows);
			return;
		}
		default: break;
		}
		const auto action = FindAction(key);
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
		if (std::exchange(on_field, false)) {
			moving = false;
			Run(MenuAction::SEARCH);
		}
		if (std::exchange(moving, false) && moved)
			actions.SetPosition(PositionText(panel_x, panel_y));
		if (std::exchange(moving_buttons, false))
			actions.SetButtonsPosition(PositionText(buttons_x, buttons_y));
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
		constexpr float CLICK = 4;
		if (std::abs(mouse_x - field_x) > CLICK || std::abs(mouse_y - field_y) > CLICK)
			on_field = false;
		if (moving && !on_field)
			MovePanel();
		if (moving_buttons)
			MoveButtons();
		if (scrolled)
			MoveBar();
	}

	void Menu::DrawTabs(Canvas& canvas, const Area& area)
	{
		int x = area.x;
		for (int i = 0; i < TAB_COUNT; ++i) {
			const auto shown = static_cast<MenuTab>(i);
			const bool current = shown == tab;
			const int width = canvas.TextWidth(TabName(shown)) + 2 * GAP;
			tabs[i] = { x, area.y, width, area.height };
			canvas.Fill(tabs[i], current ? SELECTED : tabs[i].Has(mouse_x, mouse_y) ? HOVER : BUTTON);
			if (current)
				canvas.Fill({ x, area.y + area.height - 2, width, 2 }, ACCENT);
			canvas.Text(x + GAP, area.y + 4, TabName(shown), current ? ACCENT : WHITE);
			x += width + 4;
		}
		// The key for the next one.
		const auto key = ButtonKey(MenuAction::TAB);
		canvas.Text(x + 4, area.y + 4, key, Active() ? GRAY : DISABLED);

		close = { area.x + area.width - area.height, area.y, area.height, area.height };
		const bool hover = close.Has(mouse_x, mouse_y) && dragged < 0 && !scrolled && !moving;
		canvas.Fill(close, hover ? HOVER : BUTTON);
		canvas.Text(close.x + (close.width - canvas.TextWidth("X")) / 2, area.y + 4, "X", WHITE);

		const int start = x + 4 + canvas.TextWidth(key) + GAP;
		DrawSearch(canvas, { start, area.y, close.x - 4 - start, area.height });
	}

	void Menu::DrawSearch(Canvas& canvas, const Area& area)
	{
		search_area = area;
		canvas.Fill(area, SeeThrough(DARK, actions.MenuTransparency()));
		const bool hover = area.Has(mouse_x, mouse_y) && dragged < 0 && !scrolled && !moving;
		canvas.Fill(area, hover ? HOVER : BUTTON);
		if (searching) {
			canvas.Fill({ area.x, area.y + area.height - 2, area.width, 2 }, ACCENT);
			// The end is more important than the start.
			auto text = search + "_";
			while (text.size() > 1 && canvas.TextWidth(text) > area.width - 2 * GAP)
				text.erase(0, 1);
			canvas.Text(area.x + GAP, area.y + 4, text, ACCENT);
			return;
		}
		const auto key = ButtonKey(MenuAction::SEARCH);
		canvas.Text(area.x + GAP, area.y + 4, "Search", GRAY);
		canvas.Text(area.x + area.width - GAP - canvas.TextWidth(key), area.y + 4, key, Active() ? GRAY : DISABLED);
	}

	void Menu::EndSearch()
	{
		searching = false;
		search.clear();
		results.clear();
		result_list = {};
	}

	void Menu::AddSettings(std::vector<Result>& all, MenuTab where, MenuPage from, const std::string& name)
	{
		const auto found_settings = actions.Settings(where, from);
		for (size_t i = 0; i < found_settings.size(); ++i) {
			Result result{ Result::SETTING, found_settings[i].name, name };
			result.tab = where;
			result.page = from;
			result.setting = static_cast<int>(i);
			all.push_back(result);
		}
	}

	void Menu::FindFeatures(std::vector<Result>& all)
	{
		const auto add = [&](const std::vector<MenuAction>& some, MenuTab where, MenuPage from, const std::string& name) {
			for (const auto action : some) {
				const auto& infos = ACTIONS[static_cast<int>(where)];
				const auto info = std::find_if(infos.begin(), infos.end(), [&](const ActionInfo& info) { return info.action == action; });
				Result result{ Result::BUTTON, info->text, name, KeyName(Key(where, action)) };
				result.tab = where;
				result.page = from;
				result.action = action;
				all.push_back(result);
			}
		};
		for (const auto where : { MenuTab::CAMERAS, MenuTab::PATH, MenuTab::DEMOS })
			add(OwnButtons(where, MenuPage::MAIN), where, MenuPage::MAIN, TabName(where));
		auto common = COMMON_BUTTONS;
		common.push_back(MenuAction::DETACH);
		add(common, MenuTab::CAMERAS, MenuPage::MAIN, "Every tab");
		if (cameras.empty())
			return;
		add({ MenuAction::MOMENT }, MenuTab::CAMERAS, MenuPage::AUTO, "Switching");
		AddSettings(all, MenuTab::CAMERAS, MenuPage::MAIN, TabName(MenuTab::CAMERAS));
		AddSettings(all, MenuTab::CAMERAS, MenuPage::AUTO, "Switching");
		AddSettings(all, MenuTab::PATH, MenuPage::MAIN, TabName(MenuTab::PATH));
	}

	void Menu::FindOptions(std::vector<Result>& all)
	{
		for (int i = 0; i < OPTION_PAGE_COUNT; ++i) {
			const auto from = static_cast<MenuPage>(static_cast<int>(MenuPage::CAMERA_OPTIONS) + i);
			if (from != MenuPage::KEYS)
				AddSettings(all, MenuTab::OPTIONS, from, std::string("Options, ") + OPTION_PAGES[i]);
		}
	}

	void Menu::FindKeys(std::vector<Result>& all)
	{
		std::vector<Setting> names;
		std::vector<KeyRow> what;
		AddKeyRows(names, what);
		for (size_t i = 0; i < names.size(); ++i) {
			if (names[i].heading)
				continue;
			const bool has_key = what[i].what == KeyRow::ACTION || what[i].what == KeyRow::OPEN;
			Result result{ Result::SETTING, names[i].name, "Options, Keys", has_key ? names[i].text : "" };
			result.tab = MenuTab::OPTIONS;
			result.page = MenuPage::KEYS;
			result.setting = static_cast<int>(i);
			all.push_back(result);
		}
	}

	void Menu::FindDemos(std::vector<Result>& all)
	{
		for (const auto& demo : actions.AllDemos()) {
			Result result{ Result::DEMO, demo.name, demo.map };
			result.tab = MenuTab::DEMOS;
			all.push_back(result);
		}
	}

	void Menu::AddResults(const std::string& heading, const std::vector<Result>& all)
	{
		std::vector<std::string> words;
		std::istringstream stream(Lower(search));
		for (std::string word; stream >> word;)
			words.push_back(word);
		std::string whole;
		for (const auto& word : words)
			whole += (whole.empty() ? "" : " ") + word;
		const auto has_words = [&](const std::string& text) {
			return std::all_of(words.begin(), words.end(), [&](const std::string& word) { return text.find(word) != std::string::npos; });
		};
		enum { BEST, START, NAME, REST, COUNT };
		std::vector<Result> groups[COUNT];
		for (const auto& one : all) {
			const auto name = Lower(one.name), key = Lower(one.key);
			// One letter is in too many names of keys.
			const bool for_key = one.page == MenuPage::KEYS && words.size() == 1;
			if (name == whole || (for_key && words[0] == key))
				groups[BEST].push_back(one);
			else if (name.rfind(whole, 0) == 0 || name.find(" " + whole) != std::string::npos || name.find("/" + whole) != std::string::npos)
				groups[START].push_back(one);
			else if (has_words(name) || (for_key && words[0].size() > 1 && key.rfind(words[0], 0) == 0))
				groups[NAME].push_back(one);
			else if (has_words(name + " " + Lower(one.where)))
				groups[REST].push_back(one);
		}
		bool first = true;
		for (const auto& group : groups) {
			if (first && !group.empty()) {
				results.push_back({ Result::HEADING, heading });
				first = false;
			}
			results.insert(results.end(), group.begin(), group.end());
		}
	}

	void Menu::Search()
	{
		results.clear();
		result_list.first = 0;
		found = 0;
		if (search.find_first_not_of(' ') == std::string::npos)
			return;
		std::vector<Result> features, options, all_keys;
		FindFeatures(features);
		FindOptions(options);
		FindKeys(all_keys);
		// What fits to the open page comes first.
		if (page == MenuPage::KEYS)
			AddResults("Keys", all_keys);
		if (tab == MenuTab::OPTIONS)
			AddResults("Options", options);
		AddResults("Features", features);
		if (tab == MenuTab::DEMOS) {
			std::vector<Result> demos;
			FindDemos(demos);
			AddResults("Demos", demos);
		}
		if (tab != MenuTab::OPTIONS)
			AddResults("Options", options);
		if (page != MenuPage::KEYS)
			AddResults("Keys", all_keys);
		found = results.empty() ? 0 : 1;
	}

	void Menu::SelectResult(int result)
	{
		if (results.empty())
			return;
		const int last = static_cast<int>(results.size()) - 1, direction = result < found ? -1 : 1;
		result = Clamp(result, 1, last);
		// There's always something after a heading, and before all but the first one.
		if (results[result].what == Result::HEADING)
			result += direction;
		found = result;
		// With the heading, if there's one above it.
		const int top = results[found - 1].what == Result::HEADING ? found - 1 : found;
		result_list.first = Clamp(result_list.first, found - result_list.rows + 1, top);
	}

	void Menu::GoTo(Result result)
	{
		EndSearch();
		message.clear();
		const bool everywhere = std::find(COMMON_BUTTONS.begin(), COMMON_BUTTONS.end(), result.action) != COMMON_BUTTONS.end()
			|| result.action == MenuAction::DETACH;
		if (!everywhere) {
			ShowTab(result.tab);
			if (page != result.page)
				ShowPage(result.page);
		}
		if (result.what == Result::BUTTON) {
			marked = result.action;
			message = "\"" + result.name + "\" is marked now. " + (result.key.empty() ? "Click it to use it." : "Press " + result.key + " or click it to use it.");
			return;
		}
		if (result.what == Result::DEMO) {
			result.setting = actions.ShowDemo(result.name);
			Refresh();
		}
		if (result.setting >= 0)
			SelectSetting(result.setting);
	}

	void Menu::SearchKey(int key, bool shift)
	{
		constexpr size_t LONGEST = 40;
		constexpr int WHEEL_ROWS = 3;
		switch (key) {
		case K_ESCAPE: EndSearch(); return;
		case K_ENTER: case K_KP_ENTER:
			if (!results.empty())
				GoTo(results[found]);
			return;
		case K_UPARROW: case K_KP_UPARROW: SelectResult(found - 1); return;
		case K_DOWNARROW: case K_KP_DOWNARROW: SelectResult(found + 1); return;
		case K_PGUP: case K_KP_PGUP: SelectResult(found - result_list.rows); return;
		case K_PGDN: case K_KP_PGDN: SelectResult(found + result_list.rows); return;
		case K_MWHEELUP: result_list.Scroll(result_list.first - WHEEL_ROWS); return;
		case K_MWHEELDOWN: result_list.Scroll(result_list.first + WHEEL_ROWS); return;
		case K_MOUSE1: {
			if (!Active() || search_area.Has(mouse_x, mouse_y))
				return;
			const auto& list = result_list;
			const bool on_buttons = detached && buttons_area.Has(mouse_x, mouse_y);
			if (results.empty() || on_buttons || !list.area.Has(mouse_x, mouse_y)) {
				EndSearch();
				Click();
				return;
			}
			if (list.bar.height > 0 && list.Track().Has(mouse_x, mouse_y)) {
				scrolled = &result_list;
				hold_y = mouse_y >= list.bar.y && mouse_y < list.bar.y + list.bar.height ? mouse_y - list.bar.y : list.bar.height / 2.0f;
				MoveBar();
				return;
			}
			const int row = list.first + (static_cast<int>(mouse_y) - list.area.y) / row_height;
			if (row < static_cast<int>(results.size()) && results[row].what != Result::HEADING)
				GoTo(results[row]);
			return;
		}
		case K_BACKSPACE:
			if (search.empty())
				return;
			search.pop_back();
			break;
		default: {
			const char letter = search.size() < LONGEST ? Letter(key, shift) : 0;
			if (!letter || (letter == ' ' && search.empty()))
				return;
			search += letter;
		}
		}
		Search();
	}

	void Menu::DrawResults(Canvas& canvas, const Area& area)
	{
		auto& list = result_list;
		list.rows = area.height / row_height;
		list.area = { area.x, area.y, area.width, list.rows * row_height };
		list.count = static_cast<int>(results.size());
		list.Scroll(list.first);
		canvas.Fill(list.area, SeeThrough(DARK, actions.MenuTransparency()));
		if (results.empty()) {
			list.bar = {};
			canvas.Text(area.x + GAP, area.y + 4, "Nothing has this name.", GRAY);
			return;
		}
		const int key_width = canvas.TextWidth("BACKSPACE") + 3 * GAP, where = area.width / 2;
		for (int i = list.first; i < list.count && i < list.first + list.rows; ++i) {
			const auto& shown = results[i];
			const Area row{ area.x, area.y + (i - list.first) * row_height, area.width, row_height };
			if (shown.what == Result::HEADING) {
				canvas.Text(row.x + GAP, row.y + 4, shown.name, GRAY);
				canvas.Fill({ row.x + GAP, row.y + row.height - 3, row.width - 4 * GAP, 1 }, BUTTON);
				continue;
			}
			if (i == found)
				canvas.Fill(row, SELECTED);
			else if (row.Has(mouse_x, mouse_y) && !scrolled && !list.Track().Has(mouse_x, mouse_y))
				canvas.Fill(row, BUTTON);
			canvas.Text(row.x + 2 * GAP, row.y + 4, Fit(canvas, shown.name, where - 3 * GAP), i == found ? ACCENT : WHITE);
			canvas.Text(row.x + where, row.y + 4, Fit(canvas, shown.where, row.width - where - key_width), GRAY);
			canvas.Text(row.x + row.width - 2 * GAP - canvas.TextWidth(shown.key), row.y + 4, shown.key, WHITE);
		}
		DrawBar(canvas, list);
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

	void Menu::DrawNames(Canvas& canvas)
	{
		auto& list = name_list;
		canvas.Fill(list.area, SeeThrough(DARK, actions.MenuTransparency()));
		const auto names = Names();
		const int selected = SelectedName();
		// The selected one can change in many ways, and it should be visible after that.
		if (list.count != static_cast<int>(names.size()) || shown_name != selected)
			list.first = Clamp(list.first, selected - list.rows + 1, selected);
		shown_name = selected;
		list.count = static_cast<int>(names.size());
		list.Scroll(list.first);
		for (int i = list.first; i < list.count && i < list.first + list.rows; ++i) {
			const Area row{ list.area.x, list.area.y + (i - list.first) * row_height, list.area.width, row_height };
			if (i == selected)
				canvas.Fill(row, SELECTED);
			else if (row.Has(mouse_x, mouse_y))
				canvas.Fill(row, BUTTON);
			canvas.Text(row.x + GAP, row.y + 4, Fit(canvas, names[i], row.width - 3 * GAP), i == selected ? ACCENT : WHITE);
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
		canvas.Fill(list.area, SeeThrough(DARK, actions.MenuTransparency()));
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
			if (shown.heading) {
				canvas.Text(area.x + GAP, area.y + 4, shown.name, GRAY);
				canvas.Fill({ area.x + GAP, area.y + area.height - 3, area.width - 4 * GAP, 1 }, BUTTON);
				rows.push_back({ i, area, {} });
				continue;
			}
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

	std::string Menu::ButtonText(MenuAction action)
	{
		if (page == MenuPage::KINDS && action == MenuAction::ADD)
			return "Add this kind";
		if (page == MenuPage::KINDS && action == MenuAction::REMOVE)
			return "Remove kind";
		const bool demo_selected = ShowsDemos() && !settings.empty();
		if (action == MenuAction::PLAY && demo_selected && settings[setting].folder != Setting::Folder::NO)
			return settings[setting].folder == Setting::Folder::OPEN ? "Close folder" : "Open folder";
		const auto text = action == MenuAction::SETTINGS ? "" : actions.Text(action);
		if (!text.empty())
			return text;
		// From the selected demo on.
		if (action == MenuAction::PLAY_FOLDER && demo_selected && settings[setting].folder == Setting::Folder::NO)
			return "Play from here";
		for (const auto& info : ACTIONS[static_cast<int>(ButtonTab())])
			if (info.action == action)
				return info.text;
		return "";
	}

	std::string Menu::ButtonKey(MenuAction action) const
	{
		// The key that opened this page also closes it.
		if (action == MenuAction::SETTINGS && page == MenuPage::AUTO)
			action = MenuAction::AUTO;
		const auto name = KeyName(Key(ButtonTab(), action));
		return std::find(player_keys.begin(), player_keys.end(), name) == player_keys.end() ? name : "";
	}

	std::vector<MenuAction> Menu::ShownButtons() const
	{
		if (!detached)
			return OwnButtons(tab, page);
		return OwnButtons(ButtonTab(), tab == MenuTab::OPTIONS ? MenuPage::MAIN : page);
	}

	void Menu::DrawButton(Canvas& canvas, MenuAction action, const Area& place)
	{
		const auto key = ButtonKey(action);
		const bool enabled = Enabled(action) && !Typing();
		canvas.Fill(place, enabled && Active() && place.Has(mouse_x, mouse_y) && dragged < 0 && !scrolled && !moving && !moving_buttons ? HOVER : BUTTON);
		if (action == marked) {
			canvas.Fill(place, SELECTED);
			canvas.Fill({ place.x, place.y + place.height - 2, place.width, 2 }, ACCENT);
		}
		const int y = place.y + (place.height - canvas.line) / 2;
		canvas.Text(place.x + GAP, y, Fit(canvas, ButtonText(action), place.width - 3 * GAP - canvas.TextWidth(key)), enabled ? WHITE : DISABLED);
		canvas.Text(place.x + place.width - GAP - canvas.TextWidth(key), y, key, enabled && Active() ? GRAY : DISABLED);
		buttons.push_back({ action, place });
	}

	void Menu::DrawButtons(Canvas& canvas, const Area& area)
	{
		buttons.clear();
		const int width = (area.width - (COLUMNS - 1) * 4) / COLUMNS;
		int y = area.y;
		const auto draw = [&](const std::vector<MenuAction>& some) {
			for (int i = 0; i < static_cast<int>(some.size()); ++i)
				DrawButton(canvas, some[i], { area.x + i % COLUMNS * (width + 4), y + i / COLUMNS * (row_height + 4), width, row_height });
			y += ButtonRows(some) * (row_height + 4);
		};
		const auto own = ShownButtons();
		draw(own);
		if (detached)
			y = area.y + ButtonRows(OwnButtons(MenuTab::CAMERAS, MenuPage::MAIN)) * (row_height + 4);
		if (!own.empty()) {
			canvas.Fill({ area.x, y + 1, area.width, 1 }, { 1, 1, 1, 0.2f });
			y += GAP - 2;
		}
		draw(COMMON_BUTTONS);
	}

	void Menu::DrawDetach(Canvas& canvas, const Area& place)
	{
		detach = place;
		const bool hover = Active() && detach.Has(mouse_x, mouse_y) && dragged < 0 && !scrolled && !moving && !moving_buttons;
		canvas.Fill(detach, hover ? HOVER : marked == MenuAction::DETACH ? SELECTED : BUTTON);
		canvas.Text(detach.x + GAP, detach.y + 4, detached ? "Attach" : "Detach", Typing() ? DISABLED : WHITE);
	}

	int Menu::ButtonsWidth(Canvas& canvas) const
	{
		// The widest button text with its key, in any font.
		const int button = canvas.TextWidth("Camera settings ") + canvas.TextWidth("DEL") + 3 * GAP;
		return COLUMNS * (button + 4) + 2 * GAP;
	}

	void Menu::PlaceDetached(Canvas& canvas)
	{
		// The same for all tabs, so that nothing moves away from the pointer.
		const int button_rows = ButtonRows(OwnButtons(MenuTab::CAMERAS, MenuPage::MAIN)) + ButtonRows(COMMON_BUTTONS);
		const int width = std::min(ButtonsWidth(canvas), canvas.width - 2 * GAP);
		const int height = 3 * GAP + row_height + button_rows * (row_height + 4) - 4 + GAP - 2;
		buttons_area = { Place(buttons_x, canvas.width - width), Place(buttons_y, canvas.height - height), width, height };
	}

	void Menu::DrawDetached(Canvas& canvas)
	{
		canvas.Fill(buttons_area, SeeThrough(BACKGROUND, actions.ButtonsTransparency()));
		canvas.Fill({ buttons_area.x, buttons_area.y, buttons_area.width, 2 }, ACCENT);
		const Area inside{ buttons_area.x + GAP, buttons_area.y + GAP, buttons_area.width - 2 * GAP, row_height };
		int x = inside.x;
		for (const auto shown : { MenuTab::CAMERAS, MenuTab::PATH, MenuTab::DEMOS }) {
			const bool current = shown == ButtonTab();
			auto& area = button_tabs[static_cast<int>(shown)];
			area = { x, inside.y, canvas.TextWidth(TabName(shown)) + 2 * GAP, row_height };
			const bool hover = Active() && area.Has(mouse_x, mouse_y) && !moving_buttons;
			canvas.Fill(area, current ? SELECTED : hover ? HOVER : BUTTON);
			canvas.Text(x + GAP, area.y + 4, TabName(shown), current ? ACCENT : WHITE);
			x += area.width + 4;
		}
		const int width = canvas.TextWidth("Attach") + 2 * GAP;
		DrawDetach(canvas, { inside.x + inside.width - width, inside.y, width, row_height });
		DrawButtons(canvas, { inside.x, inside.y + row_height + GAP, inside.width, 0 });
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
		screen_width = canvas.width;
		screen_height = canvas.height;
		row_height = canvas.line + 8;
		player_keys.clear();
		if (!open) {
			ReadButtonsPosition();
			if (!detached)
				return;
			ReadKeys();
			player_keys = actions.PlayerKeys();
			PlaceDetached(canvas);
			DrawDetached(canvas);
			if (pointing)
				DrawPointer(canvas);
			return;
		}
		if (escape_since >= 0 && changed_key >= 0 && actions.Time() - escape_since >= HOLD_SECONDS)
			RemoveKey();
		Refresh();
		if (PointerKey())
			player_keys = actions.PlayerKeys();

		const int line = canvas.line;
		const int width = std::min(std::max(canvas.width / 2, ButtonsWidth(canvas)), canvas.width - 2 * GAP);
		const int header = row_height + 2 * GAP;
		const auto footer = [&](const std::vector<MenuAction>& own) {
			if (detached)
				return 2 * GAP + 2 * line;
			const int separator = own.empty() ? 0 : GAP - 2;
			return GAP + (ButtonRows(own) + ButtonRows(COMMON_BUTTONS)) * (row_height + 4) + separator + GAP + 2 * line + GAP;
		};
		const int most_buttons = footer(OwnButtons(MenuTab::CAMERAS, MenuPage::MAIN));
		// All tabs have the same size, so the ones with fewer buttons have more room for their lists.
		const int room = canvas.height - 2 * GAP - header - most_buttons;
		int camera_rows = Clamp(room / row_height, 1, MOST_ROWS);
		if (detached) {
			// On a small screen, the list gets shorter to have room for both.
			constexpr int LEAST_ROWS = 6;
			PlaceDetached(canvas);
			camera_rows = Clamp((room - GAP - buttons_area.height) / row_height, std::min(LEAST_ROWS, camera_rows), camera_rows);
		}
		const int height = header + camera_rows * row_height + most_buttons;

		panel = { (canvas.width - width) / 2, (canvas.height - height) / 2, width, height };
		if (picture && picture->width < canvas.width) {
			const bool left = picture->x + picture->width / 2 < canvas.width / 2;
			panel.x = left ? canvas.width - width - GAP : GAP;
			const bool overlap = left ? picture->x + picture->width > panel.x : picture->x < panel.x + width;
			if (overlap)
				panel.y = picture->y + picture->height / 2 < canvas.height / 2 ? canvas.height - height - GAP : GAP;
		}
		if (moved) {
			panel.x = Place(panel_x, canvas.width - width);
			panel.y = Place(panel_y, canvas.height - height);
		} else if (detached && !moving_buttons && Overlap(panel, buttons_area)) {
			panel.y = buttons_area.y + buttons_area.height / 2 > canvas.height / 2 ? GAP : canvas.height - height - GAP;
		}
		title = { panel.x, panel.y, width, header };
		if (mouse_x < 0) {
			mouse_x = panel.x + panel.width / 2.0f;
			mouse_y = panel.y + panel.height / 2.0f;
		}

		// Nothing in the menu is under the pointer if there's none, or if the buttons are above it there.
		const float real_x = mouse_x, real_y = mouse_y;
		const bool held = dragged >= 0 || moving || seeking || scrolled;
		if (!Active() || (detached && !held && buttons_area.Has(mouse_x, mouse_y)))
			mouse_x = mouse_y = -1;

		canvas.Fill(panel, SeeThrough(BACKGROUND, actions.MenuTransparency()));
		if (moving || title.Has(mouse_x, mouse_y))
			canvas.Fill(title, BUTTON);
		canvas.Fill({ panel.x, panel.y, panel.width, 2 }, ACCENT);
		const int left = panel.x + GAP, inside = width - 2 * GAP;
		const int list_end = panel.y + height - footer(OwnButtons(tab, page));
		DrawTabs(canvas, { left, panel.y + GAP, inside, row_height });

		Area list{ left, panel.y + header, inside, list_end - panel.y - header };
		const bool shows_results = searching && !search.empty();
		if (tab != MenuTab::DEMOS && !shows_results) {
			const int list_width = inside * 3 / 10;
			name_list.rows = list.height / row_height;
			name_list.area = { left, list.y, list_width, name_list.rows * row_height };
			DrawNames(canvas);
			list.x += list_width + GAP;
			list.width -= list_width + GAP;
		} else {
			name_list.area = name_list.bar = {};
		}
		if (ShowsDemos() && !shows_results) {
			DrawHeadings(canvas, { list.x, list.y, list.width, row_height });
			list.y += row_height;
			// The timeline is below the list.
			list.height -= 2 * row_height + GAP;
		} else {
			timeline = {};
			headings.clear();
		}
		if (shows_results) {
			setting_list.area = setting_list.bar = {};
			rows.clear();
			DrawResults(canvas, list);
		} else {
			setting_list.rows = list.height / row_height;
			setting_list.area = { list.x, list.y, list.width, setting_list.rows * row_height };
			DrawSettings(canvas);
		}
		if (ShowsDemos() && !shows_results)
			DrawTimeline(canvas, { left, list_end - row_height, inside, row_height });
		const int detach_width = canvas.TextWidth("Detach") + 2 * GAP;
		if (!detached) {
			DrawButtons(canvas, { left, list_end + GAP, inside, 0 });
			DrawDetach(canvas, { left + inside - detach_width, panel.y + height - GAP - row_height, detach_width, row_height });
		}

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
			const auto text = shows_results ? "Enter or a click shows where it is, and Esc ends the search."
				: searching ? "Type the name of a feature, an option or a key" + std::string(ShowsDemos() ? ", or of a demo." : ".")
				: !Active() && message.empty() ? "Hold " + KeyName(PointerKey()) + " to use the menu. A right click then keeps the pointer."
				: help ? settings[shown].help : message;
			DrawWrapped(canvas, left, bottom, detached ? inside : inside - detach_width - GAP, text, message.empty() || searching ? GRAY : WHITE);
		}
		mouse_x = real_x;
		mouse_y = real_y;
		if (detached)
			DrawDetached(canvas);
		if (Active())
			DrawPointer(canvas);
	}
}
