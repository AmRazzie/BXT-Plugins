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
#include "actions.hpp"
#include "help.hpp"
#include "layout.hpp"
#include "style.hpp"
#include "symbols.hpp"
#include "times.hpp"
#include "usage.hpp"

namespace camera
{
	namespace
	{
		// The tab for options, in the same order as the pages.
		const char* const OPTION_PAGES[] = { "Default settings", "Cameras", "Campath", "Demos", "Menu", "Keybinds" };
		constexpr int OPTION_PAGE_COUNT = static_cast<int>(std::size(OPTION_PAGES));

		const char* TabName(MenuTab tab)
		{
			static const char* const NAMES[TAB_COUNT + 1] = { "Cameras", "Campath", "Demos", "Saves", "Options", "from the last time" };
			return NAMES[static_cast<int>(tab)];
		}

		MenuTab NextTab(MenuTab tab)
		{
			return static_cast<MenuTab>((static_cast<int>(tab) + 1) % TAB_COUNT);
		}

		// In the variable with the keys, for a button that shouldn't have one.
		const std::string NO_KEY = "NONE";
		constexpr double HOLD_SECONDS = 0.8;
		constexpr int PINNED_COLUMNS = 1; // At first.
		constexpr size_t LONGEST_DEMO = 60; // For a name.

		// These are gray.
		bool DoesNothing(const Setting& setting)
		{
			return setting.show == Show::SEARCH || (!setting.slider && (setting.text == "Nothing" || setting.text == "None" || setting.text == "Off" || setting.text == "Hidden"));
		}

		// The tab for what a button does.
		MenuTab HomeOf(MenuAction action)
		{
			return IsForSaves(action) ? MenuTab::SAVES : action >= MenuAction::PLAY ? MenuTab::DEMOS : MenuTab::CAMERAS;
		}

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

		// Removes the last character, which can be several bytes.
		void Erase(std::string& text)
		{
			while (!text.empty() && (static_cast<unsigned char>(text.back()) & 0xC0) == 0x80)
				text.pop_back();
			if (!text.empty())
				text.pop_back();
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

		// Draws up to two lines, split between words. The second one can have less room.
		void DrawWrapped(Canvas& canvas, int x, int y, int width, const std::string& text, const Color& color, int less = 0)
		{
			auto end = text.size();
			while (end != std::string::npos && end > 0 && canvas.TextWidth(text.substr(0, end)) > width)
				end = text.rfind(' ', end - 1);
			if (end == std::string::npos || end == 0)
				end = text.size();
			canvas.Text(x, y, Fit(canvas, text.substr(0, end), width), color);
			if (end < text.size())
				canvas.Text(x, y + canvas.line, Fit(canvas, text.substr(end + 1), width - less), color);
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
		// The small menu with the demos is beside it.
		if (mouse_when_open) {
			actions.ReadDemos();
			RefreshDemos(true);
		}
	}

	void Menu::OpenLast()
	{
		ShowTab(last_tab);
	}

	void Menu::Close()
	{
		if (open)
			last_tab = tab;
		if (open && page == MenuPage::MAIN)
			left_at[static_cast<int>(tab)] = { setting, setting_list.first };
		// Only the pinned ones stay.
		if (open && mouse_when_open) {
			pieces.clear();
			detached_buttons.clear();
		}
		open = false;
		typing = opened_for_adding = opened_for_naming = false;
		drop = {};
		if (resized.menu)
			resized.held = false;
		EndSearch();
		marked = MenuAction::NONE;
		changed_key = -1;
		escape_since = -1;
		dragged = -1;
		moving = moving_buttons = seeking = on_field = ordering = false;
		held_button = MenuAction::NONE;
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
		shows_whole = false;
		drop = {};
		if (tab == MenuTab::OPTIONS)
			options_page = page;
		dragged = -1;
		seeking = false;
		scrolled = nullptr;
		const auto& old = left_at[static_cast<int>(tab)];
		setting = page == MenuPage::MAIN ? old.setting : 0;
		setting_list.first = page == MenuPage::MAIN ? old.first : 0;
		show_setting = false;
		settings.clear();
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
		shown_name = -1;
		if (tab == MenuTab::CAMERAS || tab == MenuTab::PATH)
			button_tab = tab;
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
		if (tab != MenuTab::OPTIONS)
			return tab == MenuTab::DEMOS ? std::vector<std::string>() : tab == MenuTab::SAVES ? actions.SaveNames() : cameras;
		std::vector<std::string> names;
		for (const auto& branch : tree)
			names.push_back(branch.text);
		return names;
	}

	int Menu::SelectedName() const
	{
		if (tab != MenuTab::OPTIONS)
			return tab == MenuTab::SAVES ? actions.SelectedSaveName() : camera;
		// Its folder, if that is closed.
		auto found = std::find_if(tree.begin(), tree.end(), [&](const Branch& branch) { return !branch.folder && branch.page == page && branch.part == options_part; });
		if (found == tree.end())
			found = std::find_if(tree.begin(), tree.end(), [&](const Branch& branch) { return branch.page == page; });
		return static_cast<int>(found - tree.begin());
	}

	void Menu::ReadTree()
	{
		tree.clear();
		leaves.clear();
		for (int i = 0; i < OPTION_PAGE_COUNT; ++i) {
			const auto shown = static_cast<MenuPage>(static_cast<int>(MenuPage::NEW_CAMERA_OPTIONS) + i);
			std::vector<Setting> all;
			std::vector<KeyRow> what;
			if (shown == MenuPage::KEYS)
				AddKeyRows(all, what);
			else
				all = PageSettings(MenuTab::OPTIONS, shown);
			std::vector<std::string> names;
			for (const auto& row : all)
				if (Shows(row) && std::find(names.begin(), names.end(), row.part) == names.end())
					names.push_back(row.part);
			if (names.empty())
				names.emplace_back();
			if (shown == page && std::find(names.begin(), names.end(), options_part) == names.end())
				options_part = names.front();
			const bool folder = names.size() > 1, closed = folder && closed_pages.count(shown);
			if (folder)
				tree.push_back({ std::string(closed ? "+ " : "- ") + OPTION_PAGES[i], shown, "", true });
			for (const auto& name : names) {
				const Branch leaf{ folder ? "    " + name : OPTION_PAGES[i], shown, name, false };
				leaves.push_back(leaf);
				if (!closed)
					tree.push_back(leaf);
			}
		}
	}

	void Menu::ShowOptions(MenuPage new_page, const std::string& part)
	{
		if (new_page == page && part == options_part)
			return;
		message.clear();
		changed_key = -1;
		escape_since = -1;
		options_part = part;
		ShowPage(new_page);
	}

	void Menu::ClickName(int name)
	{
		if (tab == MenuTab::SAVES) {
			message.clear();
			actions.ClickSave(name);
			Refresh();
			return;
		}
		if (tab != MenuTab::OPTIONS) {
			SelectCamera(name);
			return;
		}
		if (name < 0 || name >= static_cast<int>(tree.size()))
			return;
		const auto clicked = tree[name];
		if (!clicked.folder) {
			ShowOptions(clicked.page, clicked.part);
			return;
		}
		if (!closed_pages.erase(clicked.page)) {
			closed_pages.insert(clicked.page);
			Refresh();
			return;
		}
		// Opening it also shows the first part, unless the player looks at one of the others.
		if (clicked.page != page)
			ShowOptions(clicked.page, std::find_if(leaves.begin(), leaves.end(), [&](const Branch& leaf) { return leaf.page == clicked.page; })->part);
		Refresh();
	}

	void Menu::MoveName(int direction)
	{
		if (tab == MenuTab::SAVES) {
			message.clear();
			actions.MoveSave(direction);
			Refresh();
			return;
		}
		if (tab != MenuTab::OPTIONS) {
			SelectCamera(camera + direction);
			return;
		}
		const auto found = std::find_if(leaves.begin(), leaves.end(), [&](const Branch& leaf) { return leaf.page == page && leaf.part == options_part; });
		const auto next = leaves[Clamp(static_cast<int>(found - leaves.begin()) + direction, 0, static_cast<int>(leaves.size()) - 1)];
		closed_pages.erase(next.page);
		ShowOptions(next.page, next.part);
	}

	void Menu::ShowPlace(int place)
	{
		if (place < 0 || place >= static_cast<int>(parts.size()))
			return;
		const auto part = parts[place];
		const auto all = PageSettings(tab, page);
		if (place < static_cast<int>(all.size()) && !Shows(all[place])) {
			shows_whole = true;
			whole_part = part;
		}
		if (tab == MenuTab::OPTIONS) {
			closed_pages.erase(page);
			options_part = part;
			if (place < static_cast<int>(all.size()))
				closed_parts.erase(all[place].group);
		} else {
			closed_parts.erase(part);
		}
		Refresh();
		const auto found = std::find(places.begin(), places.end(), place);
		if (found != places.end())
			SelectSetting(static_cast<int>(found - places.begin()));
	}

	void Menu::ToggleSwitching()
	{
		if (page != MenuPage::MAIN)
			ShowPage(MenuPage::MAIN);
		const auto is_folder = [&](size_t i) { return places[i] < 0 && settings[i].part == SWITCHING_PART; };
		const bool there = setting < static_cast<int>(settings.size()) && settings[setting].part == SWITCHING_PART;
		const bool closes = there && !closed_parts.count(SWITCHING_PART);
		if (closes)
			closed_parts.insert(SWITCHING_PART);
		else
			closed_parts.erase(SWITCHING_PART);
		Refresh();
		for (size_t i = 0; i < settings.size(); ++i) {
			if (!is_folder(i))
				continue;
			// Everything in it should be visible.
			setting = static_cast<int>(i) + !closes;
			setting_list.first = static_cast<int>(i);
			show_setting = closes;
			return;
		}
	}

	void Menu::OpenFor(MenuAction action)
	{
		if (action != MenuAction::SEARCH)
			ShowTab(HomeOf(action));
		opened_for_adding = action == MenuAction::ADD;
		opened_for_naming = action == MenuAction::SAVE_NEW;
		if (action == MenuAction::AUTO)
			closed_parts.insert(SWITCHING_PART);
		if (action == MenuAction::RENAME_DEMO) {
			// The one that was selected in the small menu.
			SelectSetting(demo_setting);
			opened_for_naming = true;
		}
		// The player has to choose a demo first.
		if (action != MenuAction::PLAY && action != MenuAction::PLAY_FOLDER && action != MenuAction::LOAD_SAVE)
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
			case MenuAction::DEMO_SLOWER:
			case MenuAction::DEMO_SPEED:
			case MenuAction::DEMO_FASTER:
				break;
			case MenuAction::RECORD_DEMO:
				if (!demo)
					return action;
				break;
			// These need the menu.
			case MenuAction::PLAY:
			case MenuAction::PLAY_FOLDER:
			case MenuAction::CLOSE:
			case MenuAction::TAB:
			case MenuAction::SCROLL:
			case MenuAction::HOLD_TURN:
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

	bool Menu::IsTurnKey(int key)
	{
		ReadKeys();
		return key != 0 && Key(MenuTab::CAMERAS, MenuAction::HOLD_TURN) == key && PointerKey() != key;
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
		std::vector<MenuTab> tabs;
		if (open || (!tab_detached && !demos_detached))
			tabs.push_back(tab);
		if (tab_detached)
			tabs.push_back(ButtonTab());
		if (demos_detached)
			tabs.push_back(MenuTab::DEMOS);
		for (const auto where : tabs) {
			const auto& all = keys[static_cast<int>(where)];
			const auto found = std::find(all.begin(), all.end(), key);
			if (found != all.end())
				return ACTIONS[static_cast<int>(where)][found - all.begin()].action;
		}
		for (size_t i = 0; i < own.size(); ++i)
			if (own[i].shown)
				for (const auto action : ButtonsOfOwn(static_cast<int>(i)))
					if (Key(TabOf(action), action) == key)
						return action;
		return MenuAction::NONE;
	}

	MenuTab Menu::TabOf(MenuAction action) const
	{
		for (const auto where : { tab, ButtonTab(), MenuTab::DEMOS, MenuTab::SAVES, MenuTab::CAMERAS })
			if (HasAction(where, action))
				return where;
		return MenuTab::PATH;
	}

	bool Menu::Uses(int key)
	{
		if (IsFixed(key) || (page == MenuPage::KINDS && key >= '1' && key <= '9'))
			return true;
		ReadKeys();
		const auto action = FindAction(key);
		return action != MenuAction::SCROLL && action != MenuAction::HOLD_TURN && Enabled(action);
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
		return tab_detached || controls_detached || demos_detached || ShowsGuide()
			|| std::any_of(own.begin(), own.end(), [](const OwnMenu& menu) { return menu.shown; });
	}

	bool Menu::TabDetached()
	{
		ReadButtonsPosition();
		return tab_detached;
	}

	bool Menu::DemosDetached()
	{
		ReadButtonsPosition();
		return demos_detached;
	}

	void Menu::ReadButtonsPosition()
	{
		if (moving_buttons || resized.held)
			return;
		own = ReadOwnMenus(actions.OwnMenus());
		layout = actions.Layout();
		tab_detached = ReadPosition(actions.ButtonsPosition(), buttons_x, buttons_y);
		controls_beside = actions.ControlsPosition() == BESIDE;
		const bool controls = controls_beside || ReadPosition(actions.ControlsPosition(), controls_x, controls_y);
		controls_detached = layout == ButtonLayout::BLOCK ? tab_detached : controls;
		demos_detached = ReadPosition(actions.DemosPosition(), demos_x, demos_y);
	}

	std::string Menu::Detach()
	{
		Detached();
		moving_buttons = false;
		if (tab_detached) {
			actions.SetButtonsPosition("");
			ReadButtonsPosition();
			return mouse_when_open ? "The buttons close with the menu now." : "The buttons are in the menu again.";
		}
		KeepPlace(layout == ButtonLayout::BLOCK ? Piece::BLOCK : Piece::TAB, buttons_x, buttons_y);
		if (buttons_x < 0) {
			const bool block = layout == ButtonLayout::BLOCK;
			buttons_x = block ? 0.5f : 1.0f;
			buttons_y = !block ? 0.0f : open && panel.y + panel.height / 2 > screen_height / 2 ? 0.0f : 1.0f;
		}
		actions.SetButtonsPosition(PositionText(buttons_x, buttons_y));
		return AfterDetaching();
	}

	std::string Menu::AfterDetaching()
	{
		ReadButtonsPosition();
		ReadKeys();
		const auto key = KeyName(PointerKey());
		return "The buttons stay on the screen now. " + (key.empty()
			? "To click them in the game, choose a \"Keybind to use the mouse\" in the options."
			: "Hold " + key + " to use them.");
	}

	void Menu::KeepPlace(Piece::What what, float& x, float& y) const
	{
		if (!Beside())
			return;
		for (const auto& piece : pieces)
			if (piece.what == what) {
				x = Part(static_cast<float>(piece.area.x), screen_width - piece.area.width);
				y = Part(static_cast<float>(piece.area.y), screen_height - piece.area.height);
			}
	}

	bool Menu::Pinned(Piece::What what) const
	{
		switch (what) {
		case Piece::BLOCK:
		case Piece::TAB: return tab_detached;
		case Piece::CONTROLS: return controls_detached;
		case Piece::DEMOS: return demos_detached;
		default: return true; // The player's own ones.
		}
	}

	void Menu::DropForPinned()
	{
		std::vector<Choice> choices;
		const auto add = [&](const std::string& text, bool pinned, std::function<std::string()> run) {
			Choice choice;
			choice.text = text + (pinned ? " (pinned)" : "");
			choice.chosen = pinned;
			choice.run = std::move(run);
			choices.push_back(std::move(choice));
		};
		add("Buttons", tab_detached, [this] { return Detach(); });
		if (layout != ButtonLayout::BLOCK)
			add("Controls", controls_detached, [this] { return DetachControls(); });
		add("Demo menu", demos_detached, [this] { return DetachDemos(); });
		for (int i = 0; i < static_cast<int>(own.size()); ++i)
			add(own[i].name, own[i].shown, [this, i] {
				own[i].shown = !own[i].shown;
				SaveOwn();
				return std::string();
			});
		OpenDrop("Pinned stay on screen", std::move(choices));
		drop.x = static_cast<float>(pinned_button.x);
		drop.y = static_cast<float>(pinned_button.y + pinned_button.height);
	}

	std::string Menu::DetachControls()
	{
		Detached();
		moving_buttons = false;
		const bool attach = controls_detached;
		// They need to be a group for that.
		if (layout == ButtonLayout::BLOCK)
			actions.SetLayout(ButtonLayout::GROUPS);
		if (attach) {
			actions.SetControlsPosition("");
			ReadButtonsPosition();
			return mouse_when_open ? "The controls close with the menu now." : "The controls for every tab are in the menu again.";
		}
		KeepPlace(Piece::CONTROLS, controls_x, controls_y);
		actions.SetControlsPosition(controls_x < 0 ? BESIDE : PositionText(controls_x, controls_y));
		return AfterDetaching();
	}

	std::string Menu::DetachDemos()
	{
		Detached();
		moving_buttons = false;
		if (demos_detached) {
			actions.SetDemosPosition("");
			ReadButtonsPosition();
			return mouse_when_open ? "The demo menu closes with the menu now." : "The demos are only in the menu again.";
		}
		KeepPlace(Piece::DEMOS, demos_x, demos_y);
		if (demos_x < 0) {
			demos_x = 0.99f;
			demos_y = 0.5f;
		}
		actions.SetDemosPosition(PositionText(demos_x, demos_y));
		RefreshDemos(true);
		return AfterDetaching();
	}

	std::string Menu::ChooseLayout(ButtonLayout chosen)
	{
		Detached();
		const bool any = tab_detached || controls_detached;
		moving_buttons = false;
		if (any && layout != chosen) {
			if (chosen == ButtonLayout::GROUPS)
				actions.SetControlsPosition(controls_x < 0 ? BESIDE : PositionText(controls_x, controls_y));
			else if (!tab_detached)
				actions.SetButtonsPosition(controls_x < 0 ? "0.5 1" : PositionText(controls_x, controls_y));
		}
		actions.SetLayout(chosen);
		ReadButtonsPosition();
		return any ? "" : "You see this after you pin the buttons.";
	}

	std::string Menu::ResetPositions()
	{
		Detached();
		moving_buttons = false;
		const bool block = layout == ButtonLayout::BLOCK;
		if (tab_detached)
			actions.SetButtonsPosition(block ? "0.5 1" : "1 0");
		if (controls_detached && !block)
			actions.SetControlsPosition(BESIDE);
		if (demos_detached)
			actions.SetDemosPosition("0.99 0.5");
		// For the ones that get detached later.
		buttons_x = buttons_y = controls_x = controls_y = demos_x = demos_y = -1;
		actions.SetColumns(false, PINNED_COLUMNS);
		actions.SetColumns(true, PINNED_COLUMNS);
		actions.SetButtonOrder("");
		auto sizes = ReadSizes(actions.Sizes());
		sizes.erase("block");
		sizes.erase("demos");
		actions.SetSizes(SizesText(sizes));
		ReadButtonsPosition();
		return "The buttons are where they were at first.";
	}

	std::string Menu::EditOrder()
	{
		ReadButtonsPosition();
		ShowTab(ButtonTab());
		ordering = true;
		return "Drag the buttons into the order that you want, also on the other tab. \"Done\" or Esc ends this.";
	}

	void Menu::MoveInOrder()
	{
		for (const auto list : { &buttons, &detached_buttons })
			for (const auto& button : *list) {
				if (!button.area.Has(mouse_x, mouse_y) || button.action == held_button || button.own != held_own)
					continue;
				if (held_own >= 0) {
					auto& names = own[held_own].buttons;
					const auto from = std::find(names.begin(), names.end(), ActionName(held_button));
					const auto to = std::find(names.begin(), names.end(), ActionName(button.action));
					if (from == names.end() || to == names.end())
						return;
					const auto place = to - names.begin();
					const auto name = *from;
					names.erase(from);
					names.insert(names.begin() + place, name);
					SaveOwn();
					detached_buttons.clear();
					return;
				}
				const auto common = CommonButtons();
				const bool controls = Has(common, held_button);
				auto group = controls ? common : TabButtons(ButtonTab(), MenuPage::MAIN);
				const auto from = std::find(group.begin(), group.end(), held_button);
				const auto to = std::find(group.begin(), group.end(), button.action);
				if (from == group.end() || to == group.end())
					return;
				const auto place = to - group.begin();
				group.erase(from);
				group.insert(group.begin() + place, held_button);
				auto orders = ReadOrders(actions.ButtonOrder());
				auto& names = orders[controls ? ORDER_OF_CONTROLS : OrderName(ButtonTab())];
				names.clear();
				for (const auto action : group)
					names.push_back(ActionName(action));
				actions.SetButtonOrder(OrdersText(orders));
				// They are at other places in the next frame.
				buttons.clear();
				detached_buttons.clear();
				return;
			}
	}

	MenuAction Menu::DetachedAction(int key, bool demo)
	{
		ReadKeys();
		std::vector<MenuAction> shown;
		if (tab_detached) {
			shown = OwnButtons(ButtonTab(), MenuPage::MAIN);
			const auto others = WithoutButton(ButtonTab());
			shown.insert(shown.end(), others.begin(), others.end());
		}
		if (controls_detached)
			shown.insert(shown.end(), COMMON_BUTTONS.begin(), COMMON_BUTTONS.end());
		if (demos_detached || controls_detached)
			shown.insert(shown.end(), { MenuAction::DEMO_PAUSE, MenuAction::DEMO_BACK, MenuAction::DEMO_FORWARD });
		if (demos_detached)
			for (const auto action : OwnButtons(MenuTab::DEMOS, MenuPage::MAIN))
				// The game may need Enter.
				if (action != MenuAction::PLAY || pointing)
					shown.push_back(action);
		for (size_t i = 0; i < own.size(); ++i)
			if (own[i].shown)
				for (const auto action : ButtonsOfOwn(static_cast<int>(i)))
					shown.push_back(action);
		shown.insert(shown.end(), { MenuAction::DETACH, MenuAction::DETACH_CONTROLS, MenuAction::DETACH_DEMOS });
		// These are in the menu, and not a button.
		if (tab_detached && ButtonTab() == MenuTab::CAMERAS)
			shown.insert(shown.end(), { MenuAction::AUTO, MenuAction::MOMENT });
		if (PointerKey())
			shown.push_back(MenuAction::SEARCH);
		for (const auto action : shown)
			if (Key(TabOf(action), action) == key && (demo ? action != MenuAction::RECORD_DEMO : !OnlyInDemo(action)))
				return action;
		return MenuAction::NONE;
	}

	const Setting* Menu::SelectedDemo() const
	{
		if (HasDemoPiece())
			return demo_setting < static_cast<int>(demo_rows.size()) ? &demo_rows[demo_setting] : nullptr;
		return ShowsDemos() && setting < static_cast<int>(settings.size()) ? &settings[setting] : nullptr;
	}

	void Menu::RefreshDemos(bool now)
	{
		constexpr double SECONDS = 0.25;
		if (!now && std::abs(actions.Time() - demos_read) < SECONDS)
			return;
		demos_read = actions.Time();
		demo_rows = actions.Settings(MenuTab::DEMOS, MenuPage::MAIN);
		demo_setting = Clamp(demo_setting, 0, std::max(static_cast<int>(demo_rows.size()) - 1, 0));
		demo_list.count = static_cast<int>(demo_rows.size());
		const auto playing = std::find_if(demo_rows.begin(), demo_rows.end(), [](const Setting& demo) { return demo.plays; });
		const auto name = playing == demo_rows.end() ? "" : playing->name;
		if (std::exchange(playing_demo, name) == name || name.empty())
			return;
		demo_setting = static_cast<int>(playing - demo_rows.begin());
		demo_list.Scroll(Clamp(demo_list.first, demo_setting - demo_list.rows + 1, demo_setting));
	}

	std::string Menu::RunDemo(MenuAction action)
	{
		if (!Enabled(action))
			return "";
		std::string text;
		if (action == MenuAction::PLAY)
			text = actions.Set(MenuTab::DEMOS, MenuPage::MAIN, demo_setting, 1);
		else if (action == MenuAction::PLAY_FOLDER && !actions.Enabled(action))
			text = actions.PlayFolder(demo_setting);
		else if (action == MenuAction::DELETE_DEMO)
			text = actions.DeleteDemo(demo_rows[demo_setting].path);
		else
			text = actions.Run(action);
		if (HasDemoPiece())
			RefreshDemos(true);
		if (open)
			Refresh();
		return text;
	}

	void Menu::RunDetached(MenuAction action)
	{
		if (action == MenuAction::RENAME_DEMO) {
			if (!open) {
				actions.RunInGame(action);
				return;
			}
			ShowTab(MenuTab::DEMOS);
			SelectSetting(demo_setting);
			Run(action);
		} else if (action >= MenuAction::PLAY) {
			const auto text = RunDemo(action);
			if (open)
				message = text;
			else if (!text.empty())
				actions.Tell(text);
		} else if (open) {
			Run(action);
		} else if (Enabled(action)) {
			actions.RunInGame(action);
		}
	}

	bool Menu::PointsAtDemos() const
	{
		const auto piece = PointedPiece();
		return piece && piece->what == Piece::DEMOS;
	}

	bool Menu::PointsBeside(float& x, float& y) const
	{
		x = mouse_x;
		y = mouse_y;
		return Active() && mouse_x >= 0 && !Busy() && !seeking && !guide.held && !guide_area.Has(x, y) && !PointedPiece() && !(open && panel.Has(x, y));
	}

	void Menu::Point(bool on)
	{
		if (!on) {
			KeyUp(K_MOUSE1);
			drop = {};
		}
		if (on && !pointing && !open && !PointedPiece()) {
			const auto area = Buttons();
			mouse_x = area.x + area.width / 2.0f;
			mouse_y = area.y + area.height / 2.0f;
			// Nothing is pinned, so it's for the grid.
			if (pieces.empty()) {
				mouse_x = screen_width / 2.0f;
				mouse_y = screen_height / 2.0f;
			}
		}
		// The player may have new demos.
		if (on && !pointing && !open && demos_detached) {
			actions.ReadDemos();
			RefreshDemos(true);
		}
		pointing = on;
	}

	void Menu::PointAtScreen(int width, int height)
	{
		screen_width = width;
		screen_height = height;
		mouse_x = width / 2.0f;
		mouse_y = height / 2.0f;
		pointing = true;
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
				message = name + " already opens the menu " + (OpenKeyName(LAST_TAB) == name ? other : "with the tab \"" + other + "\"") + ".";
				return;
			}
			actions.SetOpenKey(row.tab, name);
			message = name + " opens and closes the menu now, instead of what it does in the game.";
			return;
		}
		if (!OpensTab(name).empty()) {
			message = name + " already opens and closes the menu.";
			return;
		}
		const auto& changed = ACTIONS[static_cast<int>(row.tab)][row.action];
		const auto without = SetKey(changed.name, keys[static_cast<int>(row.tab)][row.action], key);
		message = changed.action == MenuAction::POINTER ? "Hold " + name + " to use the menu now. The game has your mouse and keys before that."
			: "\"" + std::string(changed.text) + "\" is on " + name + " now." + (without.empty() ? "" : " \"" + without + "\" has no keybind anymore.");
		Refresh();
	}

	void Menu::RemoveKey()
	{
		const auto row = key_rows[std::exchange(changed_key, -1)];
		escape_since = -1;
		if (row.what == KeyRow::OPEN) {
			actions.SetOpenKey(row.tab, "");
			message = "No keybind opens this now. You can still open it with a command, or choose a keybind here.";
		} else {
			const auto& changed = ACTIONS[static_cast<int>(row.tab)][row.action];
			SetKey(changed.name, keys[static_cast<int>(row.tab)][row.action], 0);
			message = "\"" + std::string(changed.text) + "\" has no keybind now.";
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
		for (int i = 0; i <= TAB_COUNT; ++i)
			if (!key.empty() && OpenKeyName(static_cast<MenuTab>(i)) == key)
				return TabName(static_cast<MenuTab>(i));
		return "";
	}

	void Menu::AddKeyRows(std::vector<Setting>& settings, std::vector<KeyRow>& key_rows)
	{
		settings.clear();
		key_rows.clear();
		std::string part = "General";
		const auto add = [&](const std::string& name, const std::string& text, const KeyRow& what) {
			Setting row;
			row.name = name;
			row.text = static_cast<int>(settings.size()) == changed_key ? escape_since < 0 ? "Press a key" : "Keep holding Esc" : text.empty() ? "None" : text;
			row.slider = false;
			row.part = part;
			settings.push_back(row);
			key_rows.push_back(what);
		};
		add("When keybinds work", actions.KeysInGame() ? "Always" : "When you see their menu", { KeyRow::IN_GAME, tab, 0 });
		settings.back().help = "For the keybinds of buttons, such as F for Freecam. They work while the button's menu is on your screen, or always, also without any menu."
			+ (PointerKey() ? " You hold " + KeyName(PointerKey()) + " for them in both cases, except while a demo plays." : std::string());
		for (const auto opened : { MenuTab::CAMERAS, MenuTab::PATH, MenuTab::DEMOS, MenuTab::SAVES, MenuTab::OPTIONS })
			add(std::string("Open the tab ") + TabName(opened), OpenKeyName(opened), { KeyRow::OPEN, opened, 0 });
		add("Open the last tab", OpenKeyName(LAST_TAB), { KeyRow::OPEN, LAST_TAB, 0 });

		const auto add_actions = [&](const std::string& heading, MenuTab where, const std::vector<ActionInfo>& some) {
			part = heading;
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
		add_actions("Every tab", MenuTab::CAMERAS, COMMON_ACTIONS);
		for (const auto where : { MenuTab::CAMERAS, MenuTab::PATH, MenuTab::DEMOS, MenuTab::SAVES })
			add_actions(TabName(where), where, TAB_ACTIONS[static_cast<int>(where)]);
		part = "General";
		add("Reset keybinds", "Reset to defaults", { KeyRow::RESET, tab, 0 });
		settings.back().help = "Every button gets its default keybind again. The keybinds that open the menu stay as they are.";
	}

	// Commands can also change everything while the menu is open.
	void Menu::Refresh()
	{
		cameras = actions.Cameras();
		camera = actions.Selected();
		if (!moving && !(resized.held && resized.menu))
			moved = ReadPosition(actions.Position(), panel_x, panel_y);
		ReadButtonsPosition();
		ReadKeys();
		std::vector<Setting> all;
		if (page == MenuPage::KEYS) {
			AddKeyRows(all, key_rows);
		} else {
			all = PageSettings(tab, page);
			if (page == MenuPage::KINDS && !cameras.empty()) {
				Setting row;
				row.name = "Save as a preset";
				row.text = "Use this camera's settings";
				row.slider = false;
				all.push_back(row);
			}
		}
		has_more = tab != MenuTab::OPTIONS && std::any_of(all.begin(), all.end(), [](const Setting& row) { return row.show == Show::ALL; });
		if (tab == MenuTab::OPTIONS)
			ReadTree();
		const bool is_new = settings.empty();
		settings.clear();
		places.clear();
		parts.clear();
		std::string last_part;
		for (auto& row : all) {
			const auto part = row.part;
			parts.push_back(part);
			if (!Shows(row))
				continue;
			if (tab == MenuTab::OPTIONS && part != options_part)
				continue;
			// The tab for options has the parts at the side.
			const auto header = tab == MenuTab::OPTIONS ? row.group : part;
			const bool closed = !header.empty() && closed_parts.count(header);
			if (std::exchange(last_part, header) != header && !header.empty()) {
				Setting folder;
				folder.name = folder.part = folder.group = header;
				folder.slider = false;
				folder.folder = closed ? Setting::Folder::CLOSED : Setting::Folder::OPEN;
				folder.help = "Enter or a click opens or closes this part.";
				settings.push_back(folder);
				places.push_back(-1);
			}
			if (closed)
				continue;
			settings.push_back(std::move(row));
			places.push_back(static_cast<int>(parts.size()) - 1);
		}
		setting = Clamp(setting, 0, std::max(static_cast<int>(settings.size()) - 1, 0));
		// It starts with something that can be changed, and not with its folder.
		if (is_new && setting == 0 && settings.size() > 1 && places[0] < 0 && places[1] >= 0)
			setting = 1;
		if (cameras.empty() && (naming == Naming::CAMERA || naming == Naming::KIND))
			typing = false;
	}

	std::vector<Setting> Menu::PageSettings(MenuTab where, MenuPage from)
	{
		auto all = actions.Settings(where, from);
		if (from == MenuPage::MENU_OPTIONS) {
			own_start = static_cast<int>(all.size());
			AddOwnRows(all, own_rows);
		}
		return all;
	}

	bool Menu::Shows(const Setting& row) const
	{
		// The options have room for everything, and what does nothing now is gray there.
		return tab == MenuTab::OPTIONS || row.show == Show::SIMPLE || (row.show == Show::ALL && !actions.Simple()) || (shows_whole && row.part == whole_part);
	}

	std::string Menu::SetPlace(int place, float value)
	{
		const int own_row = page == MenuPage::MENU_OPTIONS ? place - own_start : -1;
		if (own_row < 0)
			return actions.Set(tab, page, place, value);
		return own_row < static_cast<int>(own_rows.size()) ? SetOwnRow(OwnRow(own_rows[own_row]), value) : "";
	}

	std::string Menu::SelectedPath() const
	{
		return setting < static_cast<int>(settings.size()) ? settings[setting].path : "";
	}

	void Menu::AddTyped(const std::string& text)
	{
		const size_t longest = naming == Naming::DEMO || naming == Naming::NEW_SAVE || naming == Naming::SAVE ? LONGEST_DEMO : actions.LongestName();
		if (typed.size() + text.size() <= longest && !(text == " " && typed.empty()))
			typed += text;
	}

	void Menu::TypeText(const std::string& text)
	{
		if (text.empty() || static_cast<unsigned char>(text[0]) < ' ')
			return;
		if (typing) {
			// Windows and Linux don't allow these in names of files.
			if (text.find_first_of("<>:\"/\\|?*") == std::string::npos)
				AddTyped(text);
		} else if (searching) {
			constexpr size_t MOST = 48;
			if (search.size() + text.size() > MOST || (text == " " && search.empty()))
				return;
			search += text;
			Search();
		}
	}

	void Menu::StartNaming(Naming what, const std::string& name)
	{
		naming = what;
		typed = name;
		typing = true;
		message.clear();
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
		case MenuAction::HOLD_TURN:
		case MenuAction::DETACH:
		case MenuAction::DETACH_CONTROLS:
		case MenuAction::DETACH_DEMOS:
		case MenuAction::POINTER:
		case MenuAction::SEARCH:
		case MenuAction::GUIDE:
		case MenuAction::HIDE_OWN:
		case MenuAction::ADD_TO_OWN:
			return true;
		case MenuAction::RENAME_DEMO:
		case MenuAction::DELETE_DEMO:
			return SelectedDemo() && !SelectedDemo()->path.empty();
		case MenuAction::REMOVE:
			return page == MenuPage::KINDS ? OwnPreset() : actions.Enabled(action);
		case MenuAction::PLAY:
			return (!ShowsDemos() && !HasDemoPiece()) || SelectedDemo();
		case MenuAction::PLAY_FOLDER:
			return (!ShowsDemos() && !HasDemoPiece()) || SelectedDemo() || actions.Enabled(action);
		default:
			return actions.Enabled(action);
		}
	}

	void Menu::Run(MenuAction action)
	{
		if (!Enabled(action))
			return;
		message.clear();
		if (action == MenuAction::PLAY_FOLDER && HasDemoPiece() && !ShowsDemos()) {
			message = RunDemo(action);
			return;
		}
		// With detached buttons, another tab can be open.
		if ((action == MenuAction::SAVE_NEW || action == MenuAction::LOAD_SAVE) && tab != MenuTab::SAVES) {
			ShowTab(MenuTab::SAVES);
			// The player has to choose one first.
			if (action == MenuAction::LOAD_SAVE)
				return;
		}
		const auto home = HomeOf(action);
		if (tab != home && NeedsMenu(action) && !(action == MenuAction::PLAY_FOLDER && actions.Enabled(action))) {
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
		case MenuAction::HOLD_TURN:
			message = "Hold this key in the menu and move the mouse to turn the selected camera.";
			break;
		case MenuAction::POINTER:
			message = "Hold this key to use the menu.";
			break;
		case MenuAction::DETACH:
			message = Detach();
			break;
		case MenuAction::DETACH_CONTROLS:
			message = DetachControls();
			break;
		case MenuAction::DETACH_DEMOS:
			message = DetachDemos();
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
			ToggleSwitching();
			break;
		case MenuAction::OPTIONS:
			ShowTab(tab == MenuTab::OPTIONS ? tab_before_options : MenuTab::OPTIONS);
			break;
		case MenuAction::SETTINGS:
			ShowPage(MenuPage::MAIN);
			break;
		case MenuAction::GUIDE:
			actions.GuideStep() > 0 ? EndGuide() : StartGuide();
			break;
		case MenuAction::PLAY:
			Step(setting, 1);
			break;
		case MenuAction::PLAY_FOLDER:
			message = actions.Enabled(action) ? actions.Run(action) : actions.PlayFolder(setting);
			Refresh();
			break;
		case MenuAction::RENAME:
			StartNaming(Naming::CAMERA, cameras[camera]);
			break;
		case MenuAction::SAVE_NEW:
			DropForNewSave();
			break;
		case MenuAction::RENAME_SAVE:
			StartNaming(Naming::SAVE, actions.NameOfSave());
			break;
		case MenuAction::RENAME_DEMO:
			named_demo = SelectedPath();
			StartNaming(Naming::DEMO, named_demo.substr(named_demo.rfind('/') + 1));
			break;
		case MenuAction::DELETE_DEMO:
			message = actions.DeleteDemo(SelectedPath());
			Refresh();
			break;
		case MenuAction::SIMPLE:
			shows_whole = false;
			message = actions.Run(action);
			Refresh();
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
		message = typed.empty() ? "Type a name first." : ConfirmName();
		// It tells what's wrong with the name.
		typing = !message.empty();
		if (!typing && opened_for_naming) {
			if (naming == Naming::NEW_SAVE)
				actions.Tell("Saved the cameras as \"" + typed + "\".");
			Close();
		}
		else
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
		setting = Clamp(new_setting, 0, std::max(static_cast<int>(settings.size()) - 1, 0));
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
				StartNaming(Naming::KIND, "");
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
		const int place = places[index];
		if (place < 0) {
			const auto part = settings[index].part;
			if (!closed_parts.erase(part))
				closed_parts.insert(part);
			message.clear();
			Refresh();
			return;
		}
		const auto key_row = page == MenuPage::KEYS ? key_rows[place].what : KeyRow::ACTION;
		if (key_row == KeyRow::IN_GAME) {
			actions.SetKeysInGame(!actions.KeysInGame());
			message = actions.KeysInGame() ? "The keybinds always work now, also without any menu on your screen. Keys for moving and shooting stay as they are."
				: "The keybinds only work while you see their menu now. Otherwise the keys do what they did before in the game.";
			Refresh();
			return;
		}
		if (key_row == KeyRow::RESET) {
			actions.SetKeys("");
			message = "All buttons have their default keybinds again.";
			Refresh();
			return;
		}
		if (page == MenuPage::KEYS) {
			changed_key = place;
			message = "Press the new key. Hold Esc to have no keybind, or tap it to keep the old one.";
			Refresh();
			return;
		}
		const auto& changed = settings[index];
		float value = changed.value + direction * changed.step;
		if (changed.slider) {
			// The next multiple of the step, so that every slider can get to 0.
			constexpr double NEAR_ENOUGH = 0.001;
			const double steps = changed.value / static_cast<double>(changed.step);
			value = static_cast<float>((direction > 0 ? std::floor(steps + NEAR_ENOUGH) + 1 : std::ceil(steps - NEAR_ENOUGH) - 1) * changed.step);
			value = std::min(std::max(value, changed.min), changed.max);
		} else {
			// The other end comes after the last one.
			if (value > changed.max)
				value = changed.min;
			if (value < changed.min)
				value = changed.max;
		}
		message = SetPlace(place, value);
		Refresh();
	}

	void Menu::Drag()
	{
		const auto row = std::find_if(rows.begin(), rows.end(), [&](const Row& row) { return row.setting == dragged; });
		if (row == rows.end() || dragged >= static_cast<int>(settings.size()))
			return;
		const auto& changed = settings[dragged];
		const float part = std::min(std::max((mouse_x - row->slider.x) / std::max(row->slider.width - 1, 1), 0.0f), 1.0f);
		// Multiples of the step, so that every slider can get to 0. Its ends can be something else.
		const float raw = changed.min + (changed.max - changed.min) * part;
		const float value = part <= 0 ? changed.min : part >= 1 ? changed.max
			: std::min(std::max(std::round(raw / changed.step) * changed.step, changed.min), changed.max);
		if (value == changed.value)
			return;
		message = SetPlace(places[dragged], value);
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
		const auto piece = std::find_if(pieces.begin(), pieces.end(), [&](const Piece& piece) { return piece.what == held_piece && piece.own == held_own; });
		if (piece == pieces.end())
			return;
		Area area = piece->area;
		area.x = static_cast<int>(std::lround(mouse_x - hold_x));
		area.y = static_cast<int>(std::lround(mouse_y - hold_y));
		if (piece->what != Piece::BLOCK) {
			std::vector<Area> others;
			for (const auto& other : pieces)
				if (&other != &*piece && !(other.what == Piece::CONTROLS && controls_beside && piece->what == Piece::TAB))
					others.push_back(other.area);
			const auto snapped = Snap(area, others, { 0, 0, screen_width, screen_height }, row_height / 3, GAP);
			area = snapped.area;
			line_x = snapped.line_x;
			line_y = snapped.line_y;
		}
		if (piece->what == Piece::OWN) {
			own[held_own].x = Part(static_cast<float>(area.x), screen_width - area.width);
			own[held_own].y = Part(static_cast<float>(area.y), screen_height - area.height);
			return;
		}
		const bool controls = piece->what == Piece::CONTROLS, demos = piece->what == Piece::DEMOS;
		if (controls)
			controls_beside = false;
		(demos ? demos_x : controls ? controls_x : buttons_x) = Part(static_cast<float>(area.x), screen_width - area.width);
		(demos ? demos_y : controls ? controls_y : buttons_y) = Part(static_cast<float>(area.y), screen_height - area.height);
	}

	void Menu::SaveButtons()
	{
		constexpr int DIGITS = 4; // So that it's exactly where it snapped to.
		if (!Pinned(held_piece))
			return;
		switch (held_piece) {
		case Piece::BLOCK: actions.SetButtonsPosition(PositionText(buttons_x, buttons_y)); break;
		case Piece::TAB: actions.SetButtonsPosition(PositionText(buttons_x, buttons_y, DIGITS)); break;
		case Piece::CONTROLS: actions.SetControlsPosition(PositionText(controls_x, controls_y, DIGITS)); break;
		case Piece::DEMOS: actions.SetDemosPosition(PositionText(demos_x, demos_y, DIGITS)); break;
		case Piece::OWN: SaveOwn(); break;
		}
	}

	void Menu::MoveBar()
	{
		auto& list = *scrolled;
		const int room = list.area.height - list.bar.height;
		if (room > 0)
			list.Scroll(static_cast<int>(std::lround((mouse_y - hold_y - list.area.y) / room * (list.count - list.rows))));
	}

	const Menu::Piece* Menu::PointedPiece() const
	{
		if (guide_area.Has(mouse_x, mouse_y))
			return nullptr;
		// The last ones are above the others.
		const auto found = std::find_if(pieces.rbegin(), pieces.rend(), [&](const Piece& piece) { return piece.area.Has(mouse_x, mouse_y); });
		return found == pieces.rend() ? nullptr : &*found;
	}

	bool Menu::ClickDemos()
	{
		if (timeline.length > 0 && timeline_area.Has(mouse_x, mouse_y)) {
			seeking = true;
			return true;
		}
		auto& list = demo_list;
		if (!list.area.Has(mouse_x, mouse_y))
			return false;
		if (list.bar.height > 0 && list.Track().Has(mouse_x, mouse_y)) {
			HoldBar(list);
			return true;
		}
		const int row = list.first + (static_cast<int>(mouse_y) - list.area.y) / row_height;
		if (row < list.count) {
			demo_setting = row;
			RunDetached(MenuAction::PLAY);
		}
		return true;
	}

	bool Menu::ClickDetached()
	{
		if (ClickGuide())
			return true;
		if (HoldCorner())
			return true;
		const auto pointed = PointedPiece();
		if (!pointed)
			return false;
		const auto piece = *pointed;
		for (int i = 0; i < TAB_COUNT; ++i)
			if (button_tabs[i].Has(mouse_x, mouse_y)) {
				ShowTab(static_cast<MenuTab>(i));
				return true;
			}
		if (!ordering)
			for (const auto list : { &small_buttons, &detached_buttons })
				for (const auto& button : *list)
					if (button.area.Has(mouse_x, mouse_y)) {
						if (Enabled(button.action)) usage::Button(button.action, button.own >= 0 ? "own menu" : "pinned menu");
						if (button.action == MenuAction::ADD_TO_OWN) {
							DropForAdding(piece.own);
						} else if (button.action != MenuAction::HIDE_OWN) {
							RunDetached(MenuAction(button.action));
						} else if (piece.own >= 0) {
							own[piece.own].shown = false;
							SaveOwn();
						}
						return true;
					}
		if (ordering && HoldButton(detached_buttons))
			return true;
		if (piece.what == Piece::DEMOS && ClickDemos())
			return true;
		moving_buttons = true;
		held_piece = piece.what;
		held_own = piece.own;
		hold_x = mouse_x - piece.area.x;
		hold_y = mouse_y - piece.area.y;
		return true;
	}

	bool Menu::HoldButton(const std::vector<Button>& list)
	{
		for (const auto& button : list)
			if (button.area.Has(mouse_x, mouse_y)) {
				held_button = button.action;
				held_own = button.own;
				return true;
			}
		return false;
	}

	void Menu::HoldBar(List& list)
	{
		scrolled = &list;
		// Next to the bar, its middle goes to the pointer.
		hold_y = mouse_y >= list.bar.y && mouse_y < list.bar.y + list.bar.height ? mouse_y - list.bar.y : list.bar.height / 2.0f;
		MoveBar();
	}

	void Menu::Click()
	{
		float x, y;
		const bool beside = PointsBeside(x, y);
		if (ClickDetached())
			return;
		if (beside) {
			actions.ClickScreen(x, y);
			message.clear();
			Refresh();
			return;
		}
		if (done.Has(mouse_x, mouse_y)) {
			ordering = false;
			message.clear();
			return;
		}
		for (const auto& button : small_buttons)
			if (button.area.Has(mouse_x, mouse_y)) {
				usage::Button(button.action, "menu");
				Run(MenuAction(button.action));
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
		if (pinned_button.Has(mouse_x, mouse_y)) {
			DropForPinned();
			return;
		}
		if (actions_button.Has(mouse_x, mouse_y)) {
			DropForActions();
			return;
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
			HoldBar(*list);
			return;
		}
		if (ordering) {
			HoldButton(buttons);
			return;
		}
		for (const auto& button : buttons) {
			if (button.area.Has(mouse_x, mouse_y)) {
				if (Enabled(button.action)) usage::Button(button.action, "menu");
				Run(button.action);
				return;
			}
		}
		const int lock = LockUnderPointer();
		if (lock >= 0) {
			message = actions.ToggleLock(lock);
			Refresh();
			return;
		}
		if (name_list.area.Has(mouse_x, mouse_y)) {
			const int row = name_list.first + (static_cast<int>(mouse_y) - name_list.area.y) / row_height;
			if (row < static_cast<int>(Names().size()))
				ClickName(row);
			return;
		}
		for (const auto& row : rows) {
			if (!row.area.Has(mouse_x, mouse_y) || row.setting >= static_cast<int>(settings.size()))
				continue;
			setting = row.setting;
			// A little next to the slider is also right.
			const Area slider{ row.slider.x - GAP, row.area.y, row.slider.width + 2 * GAP, row.area.height };
			if (ListsChoices(settings[setting]) && places[setting] >= 0) {
				DropForSetting(setting);
			} else if (!settings[setting].slider || !slider.Has(mouse_x, mouse_y)) {
				Step(setting, 1);
			} else {
				dragged = setting;
				Drag();
			}
			return;
		}
	}

	void Menu::Wheel(int direction)
	{
		constexpr int ROWS = 3;
		if (PointedPiece()) {
			if (PointsAtDemos())
				demo_list.Scroll(demo_list.first - direction * ROWS);
			return;
		}
		for (const auto list : { &name_list, &setting_list })
			if (list->area.Has(mouse_x, mouse_y))
				list->Scroll(list->first - direction * ROWS);
	}

	void Menu::KeyDown(int key, bool shift)
	{
		if (!drop.choices.empty() && !Typing()) {
			if (key == K_MOUSE1)
				ClickDrop();
			if (key == K_MOUSE1 || key == K_MWHEELUP || key == K_MWHEELDOWN)
				return;
			const int number = key - '1';
			if (drop.numbers && number >= 0 && number < static_cast<int>(drop.choices.size())) {
				Choose(number);
				return;
			}
			const bool only_for_this = key == K_ESCAPE && opened_for_naming;
			if (key != K_MOUSE1 + 1) {
				drop = {};
				opened_for_naming = false;
			}
			if (only_for_this)
				Close();
			if (key == K_ESCAPE)
				return;
		}
		if (!open) {
			float x, y;
			const bool beside = PointsBeside(x, y);
			if (Active() && key == K_MOUSE1) {
				if (!ClickDetached() && beside)
					actions.ClickScreen(x, y);
			} else if (key == K_MOUSE1 + 1) {
				RightClick();
			} else if (Active() && (key == K_MWHEELUP || key == K_MWHEELDOWN)) {
				Wheel(key == K_MWHEELUP ? 1 : -1);
			}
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
				if (opened_for_naming)
					Close();
			} else if (key == K_ENTER || key == K_KP_ENTER) {
				Confirm();
			} else if (key == K_BACKSPACE) {
				Erase(typed);
			} else if (const char letter = system_typing ? 0 : Letter(key, shift)) {
				AddTyped(std::string(1, letter));
			}
			return;
		}

		if (searching) {
			SearchKey(key, shift);
			return;
		}
		marked = MenuAction::NONE;
		if (ordering) {
			if (key == K_ESCAPE) {
				ordering = false;
				held_button = MenuAction::NONE;
				message.clear();
			} else if (key == K_MOUSE1) {
				Click();
			} else if (FindAction(key) == MenuAction::TAB) {
				ShowTab(ButtonTab() == MenuTab::CAMERAS ? MenuTab::PATH : MenuTab::CAMERAS);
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
		case K_MOUSE1 + 1:
			// If the player chose this key for something, that still works where there's nothing for a click.
			if (RightClick())
				return;
			break;
		case K_MWHEELUP: Wheel(1); return;
		case K_MWHEELDOWN: Wheel(-1); return;
		case K_UPARROW: case K_KP_UPARROW: SelectSetting(setting - 1); return;
		case K_DOWNARROW: case K_KP_DOWNARROW: SelectSetting(setting + 1); return;
		case K_LEFTARROW: case K_KP_LEFTARROW:
			if (!settings.empty() && (settings[setting].folder == Setting::Folder::OPEN || (!ShowsDemos() && settings[setting].folder == Setting::Folder::NO)))
				Step(setting, -1);
			return;
		case K_RIGHTARROW: case K_KP_RIGHTARROW:
			if (!settings.empty() && (settings[setting].folder == Setting::Folder::CLOSED || (!ShowsDemos() && settings[setting].folder == Setting::Folder::NO)))
				Step(setting, 1);
			return;
		case K_ENTER: case K_KP_ENTER: Step(setting, 1); return;
		case K_PGUP: case K_KP_PGUP: case K_PGDN: case K_KP_PGDN: {
			const int direction = key == K_PGUP || key == K_KP_PGUP ? -1 : 1;
			if (tab != MenuTab::DEMOS)
				MoveName(direction);
			else
				SelectSetting(setting + direction * setting_list.rows);
			return;
		}
		default: break;
		}
		const auto action = FindAction(key);
		if (action != MenuAction::NONE && Enabled(action)) usage::Button(action, "key");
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
		StopResizing();
		dragged = -1;
		scrolled = nullptr;
		held_button = MenuAction::NONE;
		if (std::exchange(seeking, false) && timeline.length > 0) {
			const auto text = actions.MoveDemo(PointedTime());
			if (open)
				message = text;
			else if (!text.empty())
				actions.Tell(text);
		}
		if (std::exchange(on_field, false)) {
			moving = false;
			usage::Button(MenuAction::SEARCH, "menu");
			Run(MenuAction::SEARCH);
		}
		if (std::exchange(moving, false) && moved)
			actions.SetPosition(PositionText(panel_x, panel_y));
		if (std::exchange(moving_buttons, false))
			SaveButtons();
		line_x = line_y = -1;
		guide.held = false;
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
		if (guide.held)
			MoveGuide();
		if (moving_buttons)
			MoveButtons();
		if (held_button != MenuAction::NONE)
			MoveInOrder();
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
			canvas.Box(tabs[i], current ? SELECTED : tabs[i].Has(mouse_x, mouse_y) ? HOVER : canvas.styled ? Color{ 0, 0, 0, 0 } : BUTTON, RADIUS);
			if (current) {
				const int under = canvas.styled ? 3 : 2;
				canvas.Fill({ x, area.y + area.height - under, width, under }, ACCENT);
			}
			canvas.Text(x + GAP, area.y + 4, TabName(shown), current ? ACCENT : WHITE);
			if (GuideMarksTab(shown))
				DrawMark(canvas, tabs[i]);
			x += width + 4;
		}
		// The key for the next one.
		const auto key = ButtonKey(MenuAction::TAB);
		canvas.Text(x + 4, area.y + 4, key, KeysWork() ? GRAY : DISABLED);

		// With a title bar, it's there.
		close = { area.x + area.width - area.height, canvas.styled ? panel.y + 2 : area.y, area.height, area.height };
		const bool hover = close.Has(mouse_x, mouse_y) && dragged < 0 && !scrolled && !moving;
		if (canvas.styled) {
			canvas.Box(close, hover ? HOVER : Color{ 0, 0, 0, 0 }, RADIUS);
			if (!canvas.Icon(Symbol::CLOSE, close, hover ? WHITE : GRAY))
				canvas.Text(close.x + (close.width - canvas.TextWidth("X")) / 2, close.y + 4, "X", WHITE);
		} else {
			canvas.Fill(close, hover ? HOVER : BUTTON);
			canvas.Text(close.x + (close.width - canvas.TextWidth("X")) / 2, area.y + 4, "X", WHITE);
		}

		const int start = x + 4 + canvas.TextWidth(key) + GAP;
		DrawSearch(canvas, { start, area.y, (canvas.styled ? area.x + area.width : close.x - 4) - start, area.height });
	}

	void Menu::DrawSearch(Canvas& canvas, const Area& area)
	{
		search_area = area;
		canvas.Box(area, SeeThrough(DARK, actions.MenuTransparency()), RADIUS);
		const bool hover = area.Has(mouse_x, mouse_y) && dragged < 0 && !scrolled && !moving;
		canvas.Box(area, hover ? HOVER : BUTTON, RADIUS);
		canvas.Border(area, searching ? ACCENT : EDGE, RADIUS);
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
		canvas.Text(area.x + area.width - GAP - canvas.TextWidth(key), area.y + 4, key, KeysWork() ? GRAY : DISABLED);
	}

	void Menu::EndSearch()
	{
		searching = false;
		search.clear();
		results.clear();
		found_demos.clear();
		closed_folders.clear();
		result_list = {};
	}

	void Menu::AddSettings(std::vector<Result>& all, MenuTab where, MenuPage from, const std::string& name)
	{
		const auto found_settings = PageSettings(where, from);
		for (size_t i = 0; i < found_settings.size(); ++i) {
			const auto& part = found_settings[i].part;
			Result result{ Result::SETTING, found_settings[i].name, part.empty() ? name : name + ", " + part };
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
		for (const auto where : { MenuTab::CAMERAS, MenuTab::PATH, MenuTab::DEMOS, MenuTab::SAVES })
			add(OwnButtons(where, MenuPage::MAIN), where, MenuPage::MAIN, TabName(where));
		auto only_in_list = WithoutButton(MenuTab::CAMERAS);
		only_in_list.erase(std::remove_if(only_in_list.begin(), only_in_list.end(), IsForSaves), only_in_list.end());
		add(only_in_list, MenuTab::CAMERAS, MenuPage::MAIN, "Right click on a camera");
		auto common = COMMON_BUTTONS;
		common.push_back(MenuAction::DETACH);
		common.push_back(MenuAction::DETACH_CONTROLS);
		common.push_back(MenuAction::DETACH_DEMOS);
		add(common, MenuTab::CAMERAS, MenuPage::MAIN, "Every tab");
		if (cameras.empty())
			return;
		AddSettings(all, MenuTab::CAMERAS, MenuPage::MAIN, TabName(MenuTab::CAMERAS));
		AddSettings(all, MenuTab::PATH, MenuPage::MAIN, TabName(MenuTab::PATH));
	}

	void Menu::FindOptions(std::vector<Result>& all)
	{
		for (int i = 0; i < OPTION_PAGE_COUNT; ++i) {
			const auto from = static_cast<MenuPage>(static_cast<int>(MenuPage::NEW_CAMERA_OPTIONS) + i);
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
			const bool has_key = what[i].what == KeyRow::ACTION || what[i].what == KeyRow::OPEN;
			Result result{ Result::SETTING, names[i].name, "Options, Keybinds, " + names[i].part, has_key ? names[i].text : "" };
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

	std::vector<Menu::Result> Menu::Matches(const std::vector<Result>& all) const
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
		std::vector<Result> matches;
		for (const auto& group : groups)
			matches.insert(matches.end(), group.begin(), group.end());
		return matches;
	}

	void Menu::AddResults(const std::string& heading, const std::vector<Result>& all)
	{
		const auto matches = Matches(all);
		if (!matches.empty())
			results.push_back({ Result::HEADING, heading });
		results.insert(results.end(), matches.begin(), matches.end());
	}

	void Menu::AddFolder(std::vector<Result>& list, const std::vector<Result>& inside, const std::string& folder, int depth) const
	{
		const std::string indent(depth * 4, ' ');
		// By their names in small letters, for the order.
		std::map<std::pair<std::string, std::string>, std::vector<Result>> folders;
		for (auto demo : inside) {
			const auto end = demo.name.find('/', folder.size());
			if (end == std::string::npos) {
				demo.text = indent + demo.name.substr(folder.size());
				list.push_back(demo);
				continue;
			}
			const auto name = demo.name.substr(0, end);
			folders[{ Lower(name), name }].push_back(demo);
		}
		for (const auto& found_folder : folders) {
			const auto& name = found_folder.first.second;
			const auto& demos = found_folder.second;
			const bool closed = closed_folders.count(name) != 0;
			Result row{ Result::FOLDER, name, std::to_string(demos.size()) + (demos.size() == 1 ? " demo" : " demos") };
			row.text = indent + (closed ? "+ " : "- ") + name.substr(folder.size()) + "/";
			list.push_back(row);
			if (!closed)
				AddFolder(list, demos, name + "/", depth + 1);
		}
	}

	void Menu::ToggleFolder(int result)
	{
		const auto name = results[result].name;
		if (!closed_folders.erase(name))
			closed_folders.insert(name);
		const auto is_demo = [](const Result& result) { return result.what == Result::DEMO || result.what == Result::FOLDER; };
		const auto start = std::find_if(results.begin(), results.end(), is_demo);
		const auto after = results.erase(start, std::find_if_not(start, results.end(), is_demo));
		std::vector<Result> list;
		AddFolder(list, found_demos, "", 0);
		results.insert(after, list.begin(), list.end());
		// Everything above it is still at the same place.
		result_list.count = static_cast<int>(results.size());
		found = result;
		result_list.Scroll(result_list.first);
	}

	void Menu::ChooseResult(int result)
	{
		if (results[result].what == Result::FOLDER)
			ToggleFolder(result);
		else if (results[result].what != Result::HEADING)
			GoTo(results[result]);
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
			AddResults("Keybinds", all_keys);
		if (tab == MenuTab::OPTIONS)
			AddResults("Options", options);
		AddResults("Features", features);
		if (tab == MenuTab::DEMOS) {
			std::vector<Result> demos;
			FindDemos(demos);
			found_demos = Matches(demos);
			if (!found_demos.empty())
				results.push_back({ Result::HEADING, "Demos" });
			AddFolder(results, found_demos, "", 0);
		}
		if (tab != MenuTab::OPTIONS)
			AddResults("Options", options);
		if (page != MenuPage::KEYS)
			AddResults("Keybinds", all_keys);
		found = results.empty() ? 0 : 1;
		// Enter should go to a demo, and not close its folder.
		while (found > 0 && results[found].what == Result::FOLDER && found + 1 < static_cast<int>(results.size()) && results[found + 1].what != Result::HEADING)
			++found;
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
		const bool everywhere = Has(COMMON_BUTTONS, result.action) || result.action == MenuAction::DETACH || result.action == MenuAction::DETACH_CONTROLS
			|| result.action == MenuAction::DETACH_DEMOS;
		if (!everywhere) {
			ShowTab(result.tab);
			if (page != result.page)
				ShowPage(result.page);
		}
		if (result.what == Result::BUTTON && !IsForSaves(result.action) && Has(WithoutButton(MenuTab::CAMERAS), result.action)) {
			// It's only in one of these lists.
			if (cameras.empty()) {
				message = "You need a camera for that. \"New camera\" adds one.";
				return;
			}
			DropForCamera();
			drop.x = static_cast<float>(panel.x + 2 * GAP);
			drop.y = static_cast<float>(panel.y + 3 * row_height);
			for (auto& choice : drop.choices)
				choice.chosen = choice.action == result.action;
			message = "\"" + result.name + "\" is in the list that you get with a right click on a camera.";
			return;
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
		ShowPlace(result.setting);
	}

	void Menu::SearchKey(int key, bool shift)
	{
		constexpr size_t LONGEST = 40;
		constexpr int WHEEL_ROWS = 3;
		switch (key) {
		case K_ESCAPE: EndSearch(); return;
		case K_ENTER: case K_KP_ENTER:
			if (!results.empty())
				ChooseResult(found);
			return;
		case K_LEFTARROW: case K_KP_LEFTARROW: case K_RIGHTARROW: case K_KP_RIGHTARROW: {
			const bool closes = key == K_LEFTARROW || key == K_KP_LEFTARROW;
			if (!results.empty() && results[found].what == Result::FOLDER && closes == !closed_folders.count(results[found].name))
				ToggleFolder(found);
			return;
		}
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
			const bool on_buttons = PointedPiece() != nullptr;
			if (results.empty() || on_buttons || !list.area.Has(mouse_x, mouse_y)) {
				EndSearch();
				Click();
				return;
			}
			if (list.bar.height > 0 && list.Track().Has(mouse_x, mouse_y)) {
				HoldBar(result_list);
				return;
			}
			const int row = list.first + (static_cast<int>(mouse_y) - list.area.y) / row_height;
			if (row < static_cast<int>(results.size()))
				ChooseResult(row);
			return;
		}
		case K_BACKSPACE:
			if (search.empty())
				return;
			Erase(search);
			break;
		default: {
			const char letter = !system_typing && search.size() < LONGEST ? Letter(key, shift) : 0;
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
			const auto& text = shown.text.empty() ? shown.name : shown.text;
			const bool folder = shown.what == Result::FOLDER, inside = shown.what != Result::FOLDER && shown.what != Result::DEMO ? false : text.rfind("    ", 0) == 0;
			const bool header = folder && !inside;
			DrawBox(canvas, row, text, folder, inside, header);
			const auto marked_area = inside || header ? InBox(row, header) : row;
			if (i == found)
				canvas.Fill(marked_area, SELECTED_IN_BOX);
			else if (row.Has(mouse_x, mouse_y) && !scrolled && !list.Track().Has(mouse_x, mouse_y))
				canvas.Fill(marked_area, BUTTON);
			canvas.Text(row.x + 2 * GAP, row.y + (header ? 5 : 4), Fit(canvas, text, where - 3 * GAP), i == found || header ? ACCENT : WHITE);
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
		canvas.Fill(list.bar, scrolled == &list || (!scrolled && Active() && list.Track().Has(mouse_x, mouse_y)) ? ACCENT : GRAY);
	}

	Area Menu::LockArea(int row) const
	{
		const int width = row_height;
		return { name_list.area.x + name_list.area.width - 2 * GAP - width, name_list.area.y + row * row_height, width, row_height };
	}

	int Menu::LockUnderPointer()
	{
		if ((tab != MenuTab::CAMERAS && tab != MenuTab::PATH) || !name_list.area.Has(mouse_x, mouse_y))
			return -1;
		const int row = (static_cast<int>(mouse_y) - name_list.area.y) / row_height, camera = name_list.first + row;
		const bool there = LockArea(row).Has(mouse_x, mouse_y) && camera < static_cast<int>(cameras.size());
		return there && actions.LockOf(camera) != MenuActions::Lock::IMPOSSIBLE ? camera : -1;
	}

	void Menu::DrawNames(Canvas& canvas)
	{
		auto& list = name_list;
		canvas.Fill(list.area, SeeThrough(DARK, actions.MenuTransparency()));
		const auto names = Names();
		const int selected = SelectedName();
		// The selected one can change in many ways, and it should be visible after that.
		if ((list.count != static_cast<int>(names.size()) && tab != MenuTab::OPTIONS && tab != MenuTab::SAVES) || shown_name != selected)
			list.first = Clamp(list.first, selected - list.rows + 1, std::max(selected, 0));
		shown_name = selected;
		list.count = static_cast<int>(names.size());
		list.Scroll(list.first);
		for (int i = list.first; i < list.count && i < list.first + list.rows; ++i) {
			const Area row{ list.area.x, list.area.y + (i - list.first) * row_height, list.area.width, row_height };
			const bool boxes = tab == MenuTab::OPTIONS || tab == MenuTab::SAVES;
			const bool inside = names[i].rfind("    ", 0) == 0, header = boxes && !inside;
			if (boxes) {
				const auto start = names[i].find_first_not_of(' ');
				const bool folder = start != std::string::npos && start <= 4 && (names[i].compare(start, 2, "- ") == 0 || names[i].compare(start, 2, "+ ") == 0);
				DrawBox(canvas, row, names[i], folder, inside, header);
			}
			const auto marked_area = boxes ? InBox(row, header) : row;
			if (i == selected)
				canvas.Fill(marked_area, boxes ? SELECTED_IN_BOX : SELECTED);
			else if (row.Has(mouse_x, mouse_y))
				canvas.Fill(marked_area, BUTTON);
			int width = row.width - 3 * GAP;
			if (tab == MenuTab::CAMERAS || tab == MenuTab::PATH) {
				const auto place = LockArea(i - list.first);
				width -= place.width;
				const auto lock = actions.LockOf(i);
				const bool hover = place.Has(mouse_x, mouse_y);
				if (lock != MenuActions::Lock::IMPOSSIBLE) {
					if (hover)
						canvas.Fill(place, HOVER);
					const bool locked = lock == MenuActions::Lock::LOCKED;
					DrawSymbol(canvas, locked ? Symbol::LOCKED : Symbol::UNLOCKED, place, canvas.line * 3 / 4, locked ? ACCENT : hover ? WHITE : GRAY);
				}
			}
			canvas.Text(row.x + GAP, row.y + (header ? 5 : 4), Fit(canvas, names[i], width), i == selected || header ? ACCENT : WHITE);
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

	std::string Menu::HowToTurn()
	{
		const auto turn = KeyName(Key(MenuTab::CAMERAS, MenuAction::HOLD_TURN));
		const auto pointer = KeyName(PointerKey());
		return turn.empty() || turn == pointer ? "" : "hold " + (pointer.empty() ? "" : pointer + " and ") + turn + " and move the mouse";
	}

	void Menu::DrawFirstSteps(Canvas& canvas, const Area& area)
	{
		const int left = area.x + GAP, end = area.y + area.height;
		int y = area.y + GAP;
		canvas.Text(left, y, Fit(canvas, "No camera on this map yet. Start with:", area.width - 2 * GAP), ACCENT);
		y += canvas.line + GAP;
		const int width = canvas.TextWidth("New camera BACKSPACE") + 3 * GAP;
		const auto step = [&](MenuAction action, const char* text) {
			if (y + row_height > end)
				return;
			DrawButton(canvas, action, { left, y, width, row_height }, small_buttons);
			canvas.Text(left + width + GAP, y + 4, Fit(canvas, text, area.width - width - 3 * GAP), GRAY);
			y += row_height + 4;
		};
		step(MenuAction::ADD, "Follows you or stands still");
		step(MenuAction::FREECAM, "Fly to a good place first");
		if (!actions.SaveNames().empty())
			step(MenuAction::LOAD_SAVE, "Cameras that you saved before");
		if (actions.Enabled(MenuAction::UNDO))
			step(MenuAction::UNDO, "Takes back your last change");
		y += GAP;
		const auto how = HowToTurn();
		const auto turn = how.empty() ? std::string() : "- Turn a camera: " + how;
		const char* const tips[] = { "Then you can:", "- Right click a camera for everything it can do", "- Hold the mouse over a button to see what it's for", turn.c_str() };
		for (const auto tip : tips) {
			if (y + canvas.line + 4 > end)
				return;
			canvas.Text(left, y, Fit(canvas, tip, area.width - 2 * GAP), tip == tips[0] ? ACCENT : WHITE);
			y += canvas.line + 4;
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
			if (tab == MenuTab::CAMERAS) {
				DrawFirstSteps(canvas, list.area);
				return;
			}
			DrawWrapped(canvas, list.area.x + GAP, list.area.y + 4, list.area.width - 2 * GAP,
				ShowsDemos() ? "There are no demos in the folder of the game. \"Record demo\" makes one."
				: tab == MenuTab::SAVES ? "There are no saves yet. Place some cameras, and \"Save as new\" keeps them under a name. Changes are also saved by themselves."
				: "There's no camera on this map yet. The tab \"Cameras\" adds one.", GRAY);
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
			// A part of a camera's settings is a box, with an orange bar for its name and along its side. The
			// gap above the name is inside its row, so that all rows stay the same size.
			const bool boxed = !ShowsDemos() && !(tab == MenuTab::OPTIONS ? shown.group : shown.part).empty();
			const bool heading = shown.folder != Setting::Folder::NO;
			if (boxed)
				DrawBox(canvas, { area.x, area.y, area.width - GAP / 2, area.height }, "", false, !heading, heading);
			if (ShowsDemos()) {
				// Folders are the headers here, and demos without one have no box.
				const bool inside = shown.name.rfind("    ", 0) == 0, header = heading && !inside;
				DrawBox(canvas, area, shown.name, heading, inside, header);
				const auto marked_area = inside || header ? InBox(area, header) : area;
				if (i == setting)
					canvas.Fill(marked_area, SELECTED_IN_BOX);
				else if (hover)
					canvas.Fill(marked_area, BUTTON);
				DrawDemo(canvas, shown, header ? Area{ area.x, area.y + 1, area.width, area.height } : area, i == setting || header ? ACCENT : WHITE, WHITE);
				rows.push_back({ i, area, {} });
				continue;
			}
			if (i == setting)
				canvas.Fill(area, BUTTON);
			if (heading) {
				if (hover && i != setting)
					canvas.Fill(area, BUTTON);
				canvas.Text(area.x + GAP, area.y + 5, (shown.folder == Setting::Folder::OPEN ? "- " : "+ ") + shown.name, boxed || i == setting ? ACCENT : WHITE);
				rows.push_back({ i, area, {} });
				continue;
			}
			const int indent = boxed ? canvas.TextWidth("- ") : 0;
			canvas.Text(area.x + GAP + indent, area.y + 4, Fit(canvas, shown.name, name_width - 2 * GAP - indent), i == setting ? ACCENT : DoesNothing(shown) ? GRAY : WHITE);
			const Area whole{ area.x + name_width, area.y + 2, area.width - name_width - 2 * GAP, area.height - 4 };
			Area slider{ whole.x, area.y + area.height / 2 - 2, whole.width - value_width, 4 };
			if (shown.slider) {
				const float part = std::min(std::max((shown.value - shown.min) / (shown.max - shown.min), 0.0f), 1.0f);
				const int filled = static_cast<int>(part * (slider.width - 1));
				canvas.Fill(slider, { 1, 1, 1, 0.2f });
				canvas.Fill({ slider.x, slider.y, filled, slider.height }, DoesNothing(shown) ? GRAY : ACCENT);
				if (canvas.styled)
					canvas.Dot(slider.x + filled, slider.y + slider.height / 2, 14, DoesNothing(shown) ? GRAY : ACCENT);
				else
					canvas.Fill({ slider.x + filled - 3, area.y + 5, 7, area.height - 10 }, hover ? ACCENT : DoesNothing(shown) ? GRAY : WHITE);
				canvas.Text(whole.x + whole.width - canvas.TextWidth(shown.text), area.y + 4, shown.text, DoesNothing(shown) ? GRAY : WHITE);
			} else {
				const bool on = shown.text == "On";
				if (canvas.styled && !shown.info && (on || shown.text == "Off")) {
					// A switch, like in the menus of the plugin system.
					const Area box{ whole.x + whole.width - 30, area.y + (area.height - 16) / 2, 30, 16 };
					if (hover)
						canvas.Box(whole, HOVER, RADIUS);
					canvas.Box(box, on ? (DoesNothing(shown) ? GRAY : ACCENT) : DISABLED, 8);
					canvas.Dot(on ? box.x + box.width - 8 : box.x + 8, box.y + 8, 10, on ? BACKGROUND : WHITE);
				} else {
					// Picking with the mouse is what most players want, so it stands out.
					const bool main = Beside() && shown.name == "Pick an entity" && !DoesNothing(shown);
					if (!shown.info)
						canvas.Box(whole, main ? ACCENT : hover ? HOVER : BUTTON, RADIUS);
					if (main && hover)
						canvas.Box(whole, HOVER, RADIUS);
					const bool lists = ListsChoices(shown);
					const auto text = Fit(canvas, shown.text, whole.width - GAP - (lists ? 2 * GAP : 0));
					canvas.Text(whole.x + (whole.width - canvas.TextWidth(text)) / 2, area.y + 4, text,
						main ? BACKGROUND : shown.info || DoesNothing(shown) ? GRAY : WHITE);
					if (lists)
						for (int row = 0; row < 4; ++row)
							canvas.Fill({ whole.x + whole.width - GAP - 7 + row, whole.y + whole.height / 2 - 2 + row, 7 - 2 * row, 1 }, GRAY);
				}
			}
			if (GuideMarksSetting(shown.name))
				DrawMark(canvas, { area.x, area.y, area.width - GAP, area.height });
			rows.push_back({ i, area, slider });
		}
		DrawBar(canvas, list);
	}

	std::string Menu::ButtonText(MenuAction action)
	{
		if (page == MenuPage::KINDS && action == MenuAction::ADD)
			return "Add this preset";
		if (page == MenuPage::KINDS && action == MenuAction::REMOVE)
			return "Remove preset";
		const auto demo = SelectedDemo();
		if (action == MenuAction::PLAY && demo && demo->folder != Setting::Folder::NO)
			return demo->folder == Setting::Folder::OPEN ? "Close folder" : "Open folder";
		if ((action == MenuAction::DETACH && tab_detached) || (action == MenuAction::DETACH_CONTROLS && controls_detached)
			|| (action == MenuAction::DETACH_DEMOS && demos_detached))
			return "Unpin";
		if (action == MenuAction::RENAME_DEMO || action == MenuAction::DELETE_DEMO)
			return action == MenuAction::RENAME_DEMO ? "Rename" : "Delete";
		if (action == MenuAction::HIDE_OWN)
			return "Unpin";
		if (action == MenuAction::GUIDE)
			return actions.GuideStep() > 0 ? "Close guide" : "Start guide";
		if (action == MenuAction::SIMPLE)
			return actions.Simple() ? "All settings" : "Simple settings";
		if (action == MenuAction::ADD_TO_OWN)
			return "Add a button";
		const auto text = action == MenuAction::SETTINGS ? "" : actions.Text(action);
		if (!text.empty())
			return text;
		// From the selected demo on.
		if (action == MenuAction::PLAY_FOLDER && demo && demo->folder == Setting::Folder::NO)
			return "Play from here";
		for (const auto& info : ACTIONS[static_cast<int>(TabOf(action))])
			if (info.action == action)
				return info.text;
		return "";
	}

	std::string Menu::ButtonKey(MenuAction action) const
	{
		const int key = Key(TabOf(action), action);
		// More than one tab can have the same key.
		if (key && FindAction(key) != action)
			return "";
		const auto name = KeyName(key);
		return std::find(player_keys.begin(), player_keys.end(), name) == player_keys.end() ? name : "";
	}

	std::vector<MenuAction> Menu::TabButtons(MenuTab where, MenuPage from) const
	{
		const auto all = OwnButtons(where, from);
		return from == MenuPage::MAIN && where != MenuTab::DEMOS && where != MenuTab::SAVES ? InOrder(all, ReadOrders(actions.ButtonOrder())[OrderName(where)]) : all;
	}

	std::vector<MenuAction> Menu::CommonButtons() const
	{
		const auto some = InOrder(COMMON_BUTTONS, ReadOrders(actions.ButtonOrder())[ORDER_OF_CONTROLS]);
		return HasControlsPiece() ? Useful(some) : some;
	}

	std::vector<MenuAction> Menu::Useful(std::vector<MenuAction> some) const
	{
		if (ordering || some.empty())
			return some;
		const auto first = some.front();
		some.erase(std::remove_if(some.begin(), some.end(), [&](MenuAction action) { return !actions.Enabled(action); }), some.end());
		return some.empty() ? std::vector<MenuAction>{ first } : some;
	}

	bool Menu::Offers(MenuAction action) const
	{
		return action == MenuAction::TURN ? actions.Enabled(action) : action != MenuAction::REMOVE || page != MenuPage::KINDS || OwnPreset();
	}

	std::vector<MenuAction> Menu::ShownButtons() const
	{
		const bool apart = HasTabPiece();
		if (!apart && (tab == MenuTab::OPTIONS || tab == MenuTab::DEMOS))
			return {};
		auto some = !apart ? TabButtons(tab, page) : TabButtons(ButtonTab(), tab == ButtonTab() ? page : MenuPage::MAIN);
		// The player can always change the places of all of them.
		if (!ordering)
			some.erase(std::remove_if(some.begin(), some.end(), [&](MenuAction action) { return !Offers(action); }), some.end());
		return apart && !(tab == ButtonTab() && page == MenuPage::KINDS) ? Useful(some) : some;
	}

	bool Menu::Hover(MenuAction action, const Area& area)
	{
		if (!Active() || !area.Has(mouse_x, mouse_y) || dragged >= 0 || scrolled || moving || moving_buttons || seeking)
			return false;
		hovered = action;
		return true;
	}

	void Menu::DrawButton(Canvas& canvas, MenuAction action, const Area& place, std::vector<Button>& drawn)
	{
		const auto key = ButtonKey(action);
		const bool enabled = ordering || (Enabled(action) && !Typing());
		const bool hover = Hover(action, place);
		canvas.Box(place, (action == held_button && ordering) || (enabled && hover && held_button == MenuAction::NONE) ? HOVER : BUTTON, RADIUS);
		if (action == marked) {
			canvas.Fill(place, SELECTED);
			canvas.Fill({ place.x, place.y + place.height - 2, place.width, 2 }, ACCENT);
		}
		const int y = place.y + (place.height - canvas.line) / 2;
		canvas.Text(place.x + GAP, y, Fit(canvas, ButtonText(action), place.width - 3 * GAP - canvas.TextWidth(key)), enabled ? WHITE : DISABLED);
		canvas.Text(place.x + place.width - GAP - canvas.TextWidth(key), y, key, enabled && KeysWork() ? GRAY : DISABLED);
		if (GuideMarks(action))
			DrawMark(canvas, place);
		drawn.push_back({ action, place });
	}

	void Menu::DrawPin(Canvas& canvas, MenuAction action, const std::string& text, const Area& area, bool pinned)
	{
		canvas.Box(area, Hover(action, area) ? HOVER : marked == action ? SELECTED : BUTTON, RADIUS);
		const auto& color = Typing() ? DISABLED : pinned ? ACCENT : WHITE;
		const int height = canvas.line * 3 / 4;
		DrawSymbol(canvas, Symbol::PIN, { area.x, area.y, text.empty() ? area.width : height + 2 * GAP, area.height }, height, color);
		if (!text.empty())
			canvas.Text(area.x + height + 2 * GAP, area.y + (area.height - canvas.line) / 2, text, color);
		small_buttons.push_back({ action, area });
	}

	std::string Menu::PointedButton()
	{
		if (hovered == MenuAction::NONE)
			return "no button";
		const auto name = ActionName(hovered);
		return (name.empty() ? "play" : name) + (Enabled(hovered) ? "" : ", which has nothing to do now");
	}

	void Menu::DrawSymbolButton(Canvas& canvas, MenuAction action, const Area& area, std::vector<Button>& drawn)
	{
		const bool big = action == MenuAction::PLAY || action == MenuAction::DEMO_PAUSE;
		const bool enabled = Enabled(action) && !Typing(), on = actions.IsOn(action);
		const bool hover = Hover(action, area) && enabled;
		const bool is_marked = action == marked || (big && (marked == MenuAction::PLAY || marked == MenuAction::DEMO_PAUSE));
		canvas.Box(area, hover ? HOVER : is_marked || (on && !big) ? SELECTED : BUTTON, RADIUS);
		if (is_marked)
			canvas.Fill({ area.x, area.y + area.height - 2, area.width, 2 }, ACCENT);
		auto symbol = Symbol::PLAY;
		switch (action) {
		case MenuAction::PREVIOUS_DEMO: symbol = Symbol::PREVIOUS; break;
		case MenuAction::NEXT_DEMO: symbol = Symbol::NEXT; break;
		case MenuAction::DEMO_BACK: symbol = Symbol::BACK; break;
		case MenuAction::DEMO_FORWARD: symbol = Symbol::FORWARD; break;
		case MenuAction::DEMO_PAUSE: symbol = on ? Symbol::PLAY : Symbol::PAUSE; break;
		case MenuAction::DEMO_SLOWER: symbol = Symbol::MINUS; break;
		case MenuAction::DEMO_FASTER: symbol = Symbol::PLUS; break;
		case MenuAction::OPEN_FOLDER: symbol = Symbol::FOLDER; break;
		case MenuAction::PLAY_FOLDER: symbol = Symbol::LIST; break;
		case MenuAction::RECORD_DEMO: symbol = on ? Symbol::STOP : Symbol::RECORD; break;
		default: break;
		}
		if (action == MenuAction::DEMO_SPEED) {
			const auto text = actions.Text(action);
			canvas.Text(area.x + (area.width - canvas.TextWidth(text)) / 2, area.y + (area.height - canvas.line) / 2, text,
				!enabled ? DISABLED : hover || on ? ACCENT : WHITE);
			drawn.push_back({ action, area });
			return;
		}
		DrawSymbol(canvas, symbol, area, big ? canvas.line : canvas.line * 3 / 4,
			!enabled ? DISABLED : symbol == Symbol::RECORD ? RED : hover || (on && !big) ? ACCENT : WHITE);
		drawn.push_back({ action, area });
	}

	int Menu::SymbolsWidth() const
	{
		const int width = row_height * 3 / 2;
		return std::max(MovingWidth(), SpeedWidth() + GAP + 3 * width + 2 * 4);
	}

	int Menu::DrawSymbols(Canvas& canvas, const Area& area, bool two_rows, std::vector<Button>& drawn)
	{
		const int width = row_height * 3 / 2, high = SymbolsHeight(), low = (high - row_height) / 2;
		int x = two_rows ? area.x + (area.width - MovingWidth()) / 2 : area.x;
		const auto play = actions.Enabled(MenuAction::DEMO_PAUSE) ? MenuAction::DEMO_PAUSE : MenuAction::PLAY;
		for (const auto action : { MenuAction::PREVIOUS_DEMO, MenuAction::DEMO_BACK, play, MenuAction::DEMO_FORWARD, MenuAction::NEXT_DEMO }) {
			const bool big = action == play;
			const Area place{ x, big ? area.y : area.y + low, big ? 2 * row_height : width, big ? high : row_height };
			DrawSymbolButton(canvas, action, place, drawn);
			x += place.width + 4;
		}
		// The speed, then the others.
		const int others = SpeedWidth() + GAP + 3 * width + 2 * 4;
		x = two_rows ? area.x + (area.width - others) / 2 : area.x + area.width - others;
		const int y = two_rows ? area.y + high + 4 : area.y + low;
		for (const auto action : { MenuAction::DEMO_SLOWER, MenuAction::DEMO_SPEED, MenuAction::DEMO_FASTER }) {
			const int speed_width = action == MenuAction::DEMO_SPEED ? 2 * row_height : row_height;
			DrawSymbolButton(canvas, action, { x, y, speed_width, row_height }, drawn);
			x += speed_width + (action == MenuAction::DEMO_FASTER ? GAP : 4);
		}
		for (const auto action : { MenuAction::PLAY_FOLDER, MenuAction::OPEN_FOLDER, MenuAction::RECORD_DEMO }) {
			DrawSymbolButton(canvas, action, { x, y, width, row_height }, drawn);
			x += width + 4;
		}
		return two_rows ? high + 4 + row_height : high;
	}

	int Menu::DrawGrid(Canvas& canvas, const std::vector<MenuAction>& some, const Area& area, int columns, std::vector<Button>& drawn, int own_menu)
	{
		const int width = (area.width - (columns - 1) * 4) / columns;
		for (int i = 0; i < static_cast<int>(some.size()); ++i) {
			DrawButton(canvas, some[i], { area.x + i % columns * (width + 4), area.y + i / columns * (row_height + 4), width, row_height }, drawn);
			drawn.back().own = own_menu;
		}
		return ButtonRows(some, columns) * (row_height + 4);
	}

	// What's above the list and the settings: which list it is, and what is selected in it, with everything for that.
	void Menu::DrawHeader(Canvas& canvas, Area area, int side)
	{
		const int text_y = area.y + (area.height - canvas.line) / 2;
		if (side) {
			canvas.Text(area.x + GAP, text_y, tab == MenuTab::SAVES ? "Saves" : "Cameras", ACCENT);
			area.x += side + GAP;
			area.width -= side + GAP;
		}
		std::string name;
		if (tab == MenuTab::DEMOS) {
			if (const auto demo = SelectedDemo()) {
				const auto start = demo->name.find_first_not_of(' ');
				name = start == std::string::npos ? "" : demo->name.substr(start);
			}
		} else if (tab == MenuTab::SAVES) {
			name = actions.NameOfSave();
		} else if (page == MenuPage::KINDS) {
			name = "New camera";
		} else if (camera < static_cast<int>(cameras.size())) {
			name = cameras[camera];
		}
		// There's nothing to do with a camera while there's none, or while the player chooses a new one.
		const bool offers = tab == MenuTab::SAVES || (tab == MenuTab::DEMOS ? !name.empty() : page == MenuPage::MAIN && !cameras.empty());
		int room = area.width - GAP;
		if (offers) {
			const int width = canvas.TextWidth("Actions") + 2 * GAP;
			actions_button = { area.x + area.width - width, area.y + 1, width, area.height - 2 };
			canvas.Box(actions_button, Active() && actions_button.Has(mouse_x, mouse_y) ? HOVER : BUTTON, RADIUS);
			canvas.Text(actions_button.x + GAP, text_y, "Actions", WHITE);
			room -= width + GAP;
		}
		canvas.Heading(area.x + GAP, text_y, Fit(canvas, name, room), WHITE);
		canvas.Fill({ area.x, area.y + area.height + 1, area.width, 1 }, DIVIDER);
	}

	// The button that stands out under the cameras, and the one that starts the guide.
	void Menu::DrawNewCamera(Canvas& canvas, const Area& area)
	{
		const Area help{ area.x + area.width - area.height, area.y, area.height, area.height };
		const Area add{ area.x, area.y, area.width - area.height - 4, area.height };
		const bool enabled = Enabled(MenuAction::ADD) && !Typing();
		const bool hover = Hover(MenuAction::ADD, add);
		const int text_y = area.y + (area.height - canvas.line) / 2;
		canvas.Box(add, enabled ? ACCENT : BUTTON, RADIUS);
		if (hover)
			canvas.Box(add, HOVER, RADIUS);
		const auto text = Fit(canvas, "+ New camera", add.width - GAP);
		canvas.Text(add.x + (add.width - canvas.TextWidth(text)) / 2, text_y, text, enabled ? BACKGROUND : DISABLED);
		small_buttons.push_back({ MenuAction::ADD, add });
		canvas.Box(help, Hover(MenuAction::GUIDE, help) ? HOVER : BUTTON, RADIUS);
		canvas.Text(help.x + (help.width - canvas.TextWidth("?")) / 2, text_y, "?", WHITE);
		small_buttons.push_back({ MenuAction::GUIDE, help });
	}

	void Menu::DrawButtons(Canvas& canvas, const Area& area)
	{
		Area left = area;
		// With the shared look, there are none in the window, except the ones that play demos.
		if (Beside()) {
			if (tab != MenuTab::DEMOS)
				return;
			left.y += DrawSymbols(canvas, area, false, buttons) + 4;
			DrawTimeline(canvas, { area.x, left.y, area.width, row_height });
			return;
		}
		// The buttons for saves are only here.
		const auto own = tab == MenuTab::SAVES ? OwnButtons(tab, page) : tab_detached ? std::vector<MenuAction>() : ShownButtons();
		if (tab == MenuTab::DEMOS && !demos_detached) {
			left.y += DrawSymbols(canvas, area, false, buttons) + 4;
			DrawTimeline(canvas, { area.x, left.y, area.width, row_height });
			left.y += row_height + 4;
		} else {
			left.y += DrawGrid(canvas, own, left, COLUMNS, buttons);
		}
		if (controls_detached)
			return;
		if (left.y > area.y) {
			canvas.Fill({ area.x, left.y + 1, area.width, 1 }, { 1, 1, 1, 0.2f });
			left.y += GAP - 2;
		}
		DrawGrid(canvas, CommonButtons(), left, COLUMNS, buttons);
	}

	int Menu::DrawDetach(Canvas& canvas, int right, int y)
	{
		int x = right;
		const auto next = [&](const std::string& text) {
			const int width = canvas.TextWidth(text) + 2 * GAP;
			x -= width + 4;
			return Area{ x + 4, y, width, canvas.line + 4 };
		};
		done = {};
		if (ordering) {
			done = next("Done");
			canvas.Fill(done, done.Has(mouse_x, mouse_y) ? HOVER : SELECTED);
			canvas.Text(done.x + GAP, y + 2, "Done", ACCENT);
			return right - x;
		}
		// The title bar has these then.
		if (Beside())
			return 0;
		const auto pin = [&](MenuAction action, const std::string& text) {
			const int width = canvas.line * 3 / 4 + canvas.TextWidth(text) + 3 * GAP;
			x -= width + 4;
			DrawPin(canvas, action, text, { x + 4, y, width, canvas.line + 4 }, false);
		};
		if (tab == MenuTab::DEMOS && !demos_detached)
			pin(MenuAction::DETACH_DEMOS, "Demo menu");
		if (tab != MenuTab::DEMOS && !tab_detached)
			pin(MenuAction::DETACH, "Buttons");
		if (!controls_detached)
			pin(MenuAction::DETACH_CONTROLS, "Controls");
		return right - x;
	}

	int Menu::ButtonsWidth(Canvas& canvas) const
	{
		// The widest button text with its key, in any font.
		const int button = canvas.TextWidth("Camera settings ") + canvas.TextWidth("DEL") + 3 * GAP;
		return COLUMNS * (button + 4) + 2 * GAP;
	}

	int Menu::TabsWidth(Canvas& canvas) const
	{
		int width = -4;
		for (const auto shown : { MenuTab::CAMERAS, MenuTab::PATH })
			width += canvas.TextWidth(TabName(shown)) + 2 * GAP + 4;
		return width;
	}

	Menu::Piece Menu::Group(Canvas& canvas, bool controls, int columns) const
	{
		Piece piece;
		piece.what = controls ? Piece::CONTROLS : Piece::TAB;
		const int count = static_cast<int>(controls ? CommonButtons().size() : ShownButtons().size());
		const int button = (ButtonsWidth(canvas) - 2 * GAP) / COLUMNS, room = canvas.width - 2 * GAP;
		const int tools_width = row_height, tabs_width = controls ? 0 : TabsWidth(canvas);
		const auto resize = [&](int new_columns) {
			piece.columns = new_columns;
			// Both tabs and the pin fit next to each other.
			const int least = tabs_width + (tabs_width ? GAP : 0) + tools_width + 2 * GAP;
			piece.area.width = std::min(std::max(new_columns * button - 4 + 2 * GAP, least), room);
			const bool one_row = tabs_width + tools_width + GAP <= piece.area.width - 2 * GAP;
			const int header = one_row ? 1 : 2, button_rows = (count + new_columns - 1) / new_columns;
			piece.area.height = 3 * GAP + (header + button_rows) * (row_height + 4) - 8;
		};
		resize(Clamp(columns, 1, count));
		// The normal ones can get narrower.
		while (piece.columns > COLUMNS && piece.columns * button - 4 + 2 * GAP > room)
			resize(piece.columns - 1);
		while (piece.columns < COLUMNS && piece.area.height > canvas.height - 2 * GAP)
			resize(piece.columns + 1);
		return piece;
	}

	// Those of the tab and those that every tab has, all together.
	Menu::Piece Menu::Block(Canvas& canvas, int columns) const
	{
		Piece block;
		const auto of_tab = ShownButtons(), common = CommonButtons();
		const int button = (ButtonsWidth(canvas) - 2 * GAP) / COLUMNS;
		const auto resize = [&](int new_columns) {
			block.columns = new_columns;
			const int button_rows = ButtonRows(of_tab, new_columns) + ButtonRows(common, new_columns);
			block.area.width = std::min(std::max(new_columns * button, TabsWidth(canvas) + GAP + row_height) + 2 * GAP, canvas.width - 2 * GAP);
			block.area.height = 3 * GAP + row_height + button_rows * (row_height + 4) - 4 + GAP - 2;
		};
		resize(columns);
		while (block.columns > COLUMNS && block.columns * button > canvas.width - 4 * GAP)
			resize(block.columns - 1);
		while (block.columns < COLUMNS && block.area.height > canvas.height - 2 * GAP)
			resize(block.columns + 1);
		return block;
	}

	void Menu::PlaceDetached(Canvas& canvas)
	{
		pieces.clear();
		for (auto& area : button_tabs)
			area = {};
		const auto sizes = ReadSizes(actions.Sizes());
		// Those that only show with the open menu and weren't moved go next to it.
		std::vector<Piece> waiting;
		const auto place = [&](Piece piece, float& x, float& y) {
			auto& area = piece.area;
			if (Resizes(piece)) {
				PutResized(area, x, y);
				pieces.push_back(piece);
				return;
			}
			// Where it was before only counts if the menu isn't there now.
			if (Beside() && !Pinned(piece.what) && !(moving_buttons && held_piece == piece.what)) {
				const Area before{ PlaceAt(x, canvas.width - area.width), PlaceAt(y, canvas.height - area.height), area.width, area.height };
				if (x < 0 || Overlap(before, panel)) {
					waiting.push_back(piece);
					return;
				}
			}
			area.x = PlaceAt(x, canvas.width - area.width);
			area.y = PlaceAt(y, canvas.height - area.height);
			for (const auto& other : pieces)
				if (!moving_buttons && Overlap(area, other.area))
					area = MoveAway(area, other.area, { 0, 0, canvas.width, canvas.height }, GAP);
			pieces.push_back(piece);
		};
		if (layout == ButtonLayout::BLOCK && HasTabPiece()) {
			const auto size = sizes.find("block");
			const int most = static_cast<int>(MostButtons().size());
			const auto block = Block(canvas, size == sizes.end() ? COLUMNS : Clamp(static_cast<int>(size->second.width), 1, most));
			place(block, buttons_x, buttons_y);
		} else {
			if (HasTabPiece() && layout != ButtonLayout::BLOCK)
				place(Group(canvas, false, actions.Columns(false)), buttons_x, buttons_y);
			if (HasControlsPiece() && layout != ButtonLayout::BLOCK) {
				auto group = Group(canvas, true, actions.Columns(true));
				if (controls_detached && controls_beside)
					PutBeside(canvas, group.area);
				place(group, controls_x, controls_y);
			}
		}
		for (int i = 0; i < static_cast<int>(own.size()); ++i)
			if (own[i].shown)
				place(OwnPiece(canvas, i), own[i].x, own[i].y);
		if (!HasDemoPiece()) {
			PlaceBeside(canvas, waiting);
			return;
		}
		constexpr int WIDTH = 11, ROWS = 7, LEAST_ROWS = 2;
		Piece demos;
		demos.what = Piece::DEMOS;
		const auto size = sizes.find("demos");
		const bool sized = size != sizes.end();
		demos.area.width = sized && size->second.width > 0 ? static_cast<int>(std::lround(size->second.width * row_height)) : WIDTH * row_height;
		demos.area.width = std::min(std::max(demos.area.width, SymbolsWidth() + 2 * GAP), canvas.width - 2 * GAP);
		// The top, the timeline, and both rows of symbols.
		const int others = 4 * GAP + 3 * row_height + SymbolsHeight() + 8;
		demos.rows = Clamp((canvas.height - 2 * GAP - others) / row_height, LEAST_ROWS, sized && size->second.rows > 0 ? std::max(size->second.rows, LEAST_ROWS) : ROWS);
		demos.area.height = others + demos.rows * row_height;
		place(demos, demos_x, demos_y);
		PlaceBeside(canvas, waiting);
	}

	// Next to the menu, on the side with more room first. Nothing is put over anything else if there's room.
	void Menu::PlaceBeside(Canvas& canvas, std::vector<Piece>& waiting)
	{
		const int right = canvas.width - panel.x - panel.width - GAP, left = panel.x - GAP;
		const bool right_first = right >= left;
		for (auto& piece : waiting) {
			// Fewer buttons in a row, if that's what it takes.
			while ((piece.what == Piece::BLOCK || piece.what == Piece::TAB || piece.what == Piece::CONTROLS) && piece.columns > 1
				&& piece.area.width > std::max(right, left)) {
				const auto narrower = piece.what == Piece::BLOCK ? Block(canvas, piece.columns - 1) : Group(canvas, piece.what == Piece::CONTROLS, piece.columns - 1);
				if (narrower.columns >= piece.columns)
					break;
				piece = narrower;
			}
			auto& area = piece.area;
			const int top = std::max(std::min(panel.y, canvas.height - area.height), canvas.top);
			bool placed = false;
			for (const bool to_right : { right_first, !right_first }) {
				int x = to_right ? panel.x + panel.width + GAP : panel.x - GAP - area.width;
				while (!placed && x >= 0 && x + area.width <= canvas.width) {
					area.x = x;
					area.y = top;
					int past = x; // Where the next column starts.
					bool blocked = false;
					do {
						const auto other = std::find_if(pieces.begin(), pieces.end(), [&](const Piece& other) { return Overlap(area, other.area); });
						blocked = other != pieces.end();
						if (!blocked)
							break;
						past = to_right ? std::max(past, other->area.x + other->area.width + GAP) : std::min(past, other->area.x - GAP - area.width);
						area.y = other->area.y + other->area.height + GAP;
					} while (area.y + area.height <= canvas.height);
					placed = !blocked;
					if (past == x)
						break;
					x = past;
				}
				if (placed)
					break;
			}
			if (!placed) {
				area.x = right_first ? std::max(canvas.width - area.width, 0) : 0;
				area.y = std::max(std::min(top, canvas.height - area.height), 0);
			}
			pieces.push_back(piece);
		}
	}

	void Menu::PutBeside(const Canvas& canvas, Area area)
	{
		controls_x = 1;
		controls_y = 0;
		if (pieces.empty())
			return;
		const auto& buttons_area = pieces.front().area;
		area.x = buttons_area.x - GAP - area.width;
		if (area.x < 0)
			area.x = buttons_area.x + buttons_area.width + GAP;
		// Their tops are at the same height, or their ends in the lower half of the screen.
		const bool low = buttons_area.y + buttons_area.height / 2 > canvas.height / 2;
		area.y = low ? buttons_area.y + buttons_area.height - area.height : buttons_area.y;
		controls_x = Part(static_cast<float>(area.x), canvas.width - area.width);
		controls_y = Part(static_cast<float>(area.y), canvas.height - area.height);
	}

	void Menu::DrawDemos(Canvas& canvas, const Piece& piece, Area inside)
	{
		auto& list = demo_list;
		list.rows = piece.rows;
		list.area = { inside.x, inside.y, inside.width, piece.rows * row_height };
		list.Scroll(list.first);
		canvas.Fill(list.area, SeeThrough(DARK, actions.ButtonsTransparency()));
		if (list.count == 0)
			DrawWrapped(canvas, inside.x + GAP, inside.y + 4, inside.width - 2 * GAP, "There are no demos yet.", GRAY);
		for (int i = list.first; i < list.count && i < list.first + list.rows; ++i) {
			const auto& demo = demo_rows[i];
			const Area row{ inside.x, inside.y + (i - list.first) * row_height, inside.width, row_height };
			const bool folder = demo.folder != Setting::Folder::NO, inside = demo.name.rfind("    ", 0) == 0, header = folder && !inside;
			DrawBox(canvas, row, demo.name, folder, inside, header);
			const auto marked_area = inside || header ? InBox(row, header) : row;
			if (i == demo_setting)
				canvas.Fill(marked_area, SELECTED_IN_BOX);
			else if (Active() && !moving_buttons && !scrolled && row.Has(mouse_x, mouse_y) && !list.Track().Has(mouse_x, mouse_y))
				canvas.Fill(marked_area, BUTTON);
			canvas.Text(row.x + GAP, row.y + (header ? 5 : 4), Fit(canvas, demo.name, row.width - 3 * GAP), i == demo_setting || demo.plays || header ? ACCENT : WHITE);
		}
		DrawBar(canvas, list);
		inside.y += list.area.height + GAP;
		DrawTimeline(canvas, { inside.x, inside.y, inside.width, row_height });
		inside.y += row_height + 4;
		DrawSymbols(canvas, inside, true, detached_buttons);
	}

	void Menu::DrawPiece(Canvas& canvas, const Piece& piece)
	{
		const auto& area = piece.area;
		canvas.Box(area, SeeThrough(BACKGROUND, actions.ButtonsTransparency()), PANEL_RADIUS);
		if (canvas.styled) {
			canvas.Box({ area.x, area.y, area.width, GAP + row_height }, SeeThrough(TITLE, actions.ButtonsTransparency()), PANEL_RADIUS);
			canvas.Border(area, EDGE, PANEL_RADIUS);
		} else {
			canvas.Fill({ area.x, area.y, area.width, 2 }, ACCENT);
		}
		Area inside{ area.x + GAP, area.y + GAP, area.width - 2 * GAP, row_height };
		if (piece.what == Piece::DEMOS) {
			canvas.Text(inside.x, inside.y + 4, TabName(MenuTab::DEMOS), ACCENT);
		} else if (piece.what == Piece::OWN) {
			canvas.Text(inside.x, inside.y + 4, Fit(canvas, own[piece.own].name, inside.width - row_height - GAP), ACCENT);
		} else if (piece.what == Piece::CONTROLS) {
			canvas.Text(inside.x, inside.y + 4, "Controls", ACCENT);
		} else {
			int x = inside.x;
			for (const auto shown : { MenuTab::CAMERAS, MenuTab::PATH }) {
				const bool current = shown == ButtonTab();
				auto& tab_area = button_tabs[static_cast<int>(shown)];
				tab_area = { x, inside.y, canvas.TextWidth(TabName(shown)) + 2 * GAP, row_height };
				const bool hover = Active() && tab_area.Has(mouse_x, mouse_y) && !moving_buttons;
				canvas.Fill(tab_area, current ? SELECTED : hover ? HOVER : BUTTON);
				canvas.Text(x + GAP, tab_area.y + 4, TabName(shown), current ? ACCENT : WHITE);
				x += tab_area.width + 4;
			}
			// Below the tabs, if there's no room next to them.
			if (piece.what == Piece::TAB && x + GAP - 4 + row_height > inside.x + inside.width)
				inside.y += row_height + 4;
		}
		DrawPin(canvas, piece.what == Piece::DEMOS ? MenuAction::DETACH_DEMOS : piece.what == Piece::CONTROLS ? MenuAction::DETACH_CONTROLS
			: piece.what == Piece::OWN ? MenuAction::HIDE_OWN : MenuAction::DETACH,
			"", { inside.x + inside.width - row_height, inside.y, row_height, row_height }, Pinned(piece.what));
		inside.y += row_height + GAP;
		switch (piece.what) {
		case Piece::BLOCK:
			DrawGrid(canvas, ShownButtons(), inside, piece.columns, detached_buttons);
			inside.y += ButtonRows(ShownButtons(), piece.columns) * (row_height + 4);
			canvas.Fill({ inside.x, inside.y + 1, inside.width, 1 }, { 1, 1, 1, 0.2f });
			inside.y += GAP - 2;
			DrawGrid(canvas, CommonButtons(), inside, piece.columns, detached_buttons);
			break;
		case Piece::TAB: DrawGrid(canvas, ShownButtons(), inside, piece.columns, detached_buttons); break;
		case Piece::CONTROLS: DrawGrid(canvas, CommonButtons(), inside, piece.columns, detached_buttons); break;
		case Piece::DEMOS: DrawDemos(canvas, piece, inside); break;
		case Piece::OWN: {
			auto some = ButtonsOfOwn(piece.own);
			if (some.empty())
				some.push_back(MenuAction::ADD_TO_OWN);
			DrawGrid(canvas, some, inside, piece.columns, detached_buttons, piece.own);
			break;
		}
		}
	}

	void Menu::DrawDetached(Canvas& canvas)
	{
		detached_buttons.clear();
		// Nothing below the dropdown menu is under the pointer.
		const float real_x = mouse_x, real_y = mouse_y;
		if (open)
			DrawCorner(canvas, nullptr);
		for (const auto& piece : pieces) {
			if (!drop.choices.empty() || resized.held)
				mouse_x = mouse_y = -1;
			DrawPiece(canvas, piece);
			mouse_x = real_x;
			mouse_y = real_y;
			DrawCorner(canvas, &piece);
		}
		if (moving_buttons && line_x >= 0)
			canvas.Fill({ line_x, 0, 1, canvas.height }, ACCENT);
		if (moving_buttons && line_y >= 0)
			canvas.Fill({ 0, line_y, canvas.width, 1 }, ACCENT);
	}

	void Menu::UnderGuide(const std::function<void()>& draw)
	{
		const float real_x = mouse_x, real_y = mouse_y;
		if (guide_area.Has(mouse_x, mouse_y) && !moving_buttons)
			mouse_x = mouse_y = -1;
		draw();
		mouse_x = real_x;
		mouse_y = real_y;
	}

	void Menu::DrawHelp(Canvas& canvas)
	{
		constexpr double SECONDS = 0.3;
		if (std::exchange(last_hovered, hovered) != hovered)
			hovered_since = actions.Time();
		const auto help = ActionHelp(hovered, page);
		if (help.empty() || ordering || Typing() || actions.Time() - hovered_since < SECONDS)
			return;
		const auto name = ButtonText(hovered), key = ButtonKey(hovered);
		// Split between words, to about this width.
		const int widest = std::min(canvas.TextWidth("Fly around with a temporary camera. Your"), canvas.width - 4 * GAP);
		std::vector<std::string> lines(1);
		std::istringstream stream(help);
		for (std::string word; stream >> word;) {
			auto& line = lines.back();
			if (!line.empty() && canvas.TextWidth(line + " " + word) > widest)
				lines.push_back(word);
			else
				line += (line.empty() ? "" : " ") + word;
		}
		int width = canvas.TextWidth(name) + (key.empty() ? 0 : 2 * GAP + canvas.TextWidth(key));
		for (const auto& line : lines)
			width = std::max(width, canvas.TextWidth(line));
		width += 2 * GAP;
		const int height = (static_cast<int>(lines.size()) + 1) * canvas.line + GAP + 4;
		constexpr int POINTER = 20;
		int y = static_cast<int>(mouse_y) + POINTER;
		if (y + height > canvas.height)
			y = static_cast<int>(mouse_y) - height - 4;
		int x = static_cast<int>(mouse_x);
		if (!drop.choices.empty()) {
			// Next to the dropdown menu.
			x = drop_area.x + drop_area.width + 4;
			if (x + width > canvas.width)
				x = drop_area.x - width - 4;
			y = Clamp(static_cast<int>(mouse_y) - GAP, 0, std::max(canvas.height - height, 0));
		}
		const Area box{ Clamp(x, 0, std::max(canvas.width - width, 0)), std::max(y, 0), width, height };
		DrawPopup(canvas, box);
		canvas.Text(box.x + GAP, box.y + GAP / 2, name, ACCENT);
		canvas.Text(box.x + box.width - GAP - canvas.TextWidth(key), box.y + GAP / 2, key, GRAY);
		for (size_t i = 0; i < lines.size(); ++i)
			canvas.Text(box.x + GAP, box.y + GAP / 2 + 4 + static_cast<int>(i + 1) * canvas.line, lines[i], WHITE);
	}

	void Menu::FindRoom(const Canvas& canvas, const Area* picture)
	{
		const auto covered = [&](const Area& place) {
			int pixels = picture ? Shared(place, *picture) : 0;
			for (const auto& piece : pieces)
				pixels += Shared(place, piece.area);
			return pixels;
		};
		int least = covered(panel);
		const Area screen{ 0, 0, canvas.width, canvas.height };
		for (int i = 0; i < 9 && least > 0; ++i) {
			const auto place = AtPlace(i, panel.width, panel.height, screen, GAP);
			const int pixels = covered(place);
			if (pixels >= least)
				continue;
			least = pixels;
			panel = place;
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
		const bool hover = seeking || (Active() && area.Has(mouse_x, mouse_y) && dragged < 0 && !scrolled && !moving && !moving_buttons);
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
		canvas.Fill({ x, area.y - area.height, width, area.height }, { BACKGROUND.r, BACKGROUND.g, BACKGROUND.b });
		canvas.Fill({ x, area.y - area.height, width, area.height }, SELECTED);
		canvas.Text(x + GAP, area.y - area.height + 4, text, WHITE);
	}

	void Menu::DrawPopup(Canvas& canvas, const Area& box)
	{
		if (canvas.styled) {
			canvas.Box(box, { BACKGROUND.r, BACKGROUND.g, BACKGROUND.b }, PANEL_RADIUS);
			canvas.Border(box, EDGE, PANEL_RADIUS);
		} else {
			canvas.Fill({ box.x - 1, box.y - 1, box.width + 2, box.height + 2 }, ACCENT);
			canvas.Fill(box, BACKGROUND);
		}
	}

	void Menu::PointAt(float x, float y)
	{
		if (mouse_x < 0) {
			mouse_x = x;
			mouse_y = y;
		} else {
			MoveMouse(x - mouse_x, y - mouse_y);
		}
	}

	void Menu::DrawPointer(Canvas& canvas)
	{
		if (!canvas.own_pointer)
			return;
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
		small_buttons.clear();
		hovered = MenuAction::NONE;
		pinned_button = actions_button = {};
		if (!open) {
			if (!Detached()) {
				pieces.clear();
				detached_buttons.clear();
				if (pointing)
					DrawPointer(canvas);
				return;
			}
			timeline = {};
			if (demos_detached)
				RefreshDemos(false);
			ReadKeys();
			player_keys = actions.PlayerKeys();
			Resize(canvas);
			PlaceDetached(canvas);
			UnderGuide([&] { DrawDetached(canvas); });
			DrawGuide(canvas, picture);
			DrawDrop(canvas);
			DrawHelp(canvas);
			if (pointing)
				DrawPointer(canvas);
			return;
		}
		if (escape_since >= 0 && changed_key >= 0 && actions.Time() - escape_since >= HOLD_SECONDS)
			RemoveKey();
		Refresh();
		if (HasDemoPiece())
			RefreshDemos(false);
		if (PointerKey())
			player_keys = actions.PlayerKeys();
		Resize(canvas);
		const auto size = ReadSizes(actions.Sizes())["menu"];

		const int line = canvas.line;
		// Without buttons in it, it can be a little narrower.
		least_width = tab_detached && controls_detached ? ButtonsWidth(canvas) * 3 / 4 : ButtonsWidth(canvas);
		int usual_width = std::max(canvas.width / 2, ButtonsWidth(canvas));
		// Without buttons, it leaves room for the button menus next to it.
		if (Beside()) {
			least_width = 22 * row_height;
			usual_width = std::max(std::min(canvas.width / 2, 28 * row_height), least_width);
		}
		const int width = std::min(size.width > 0 ? std::max(static_cast<int>(std::lround(size.width * row_height)), least_width) : usual_width, canvas.width - 2 * GAP);
		const int title_bar = canvas.styled ? row_height + 4 : 0;
		const int header = title_bar + row_height + 2 * GAP;
		// Below the lists.
		const auto footer = [&](MenuTab where, MenuPage from) {
			int buttons_height = 0;
			if (Beside())
				buttons_height = where == MenuTab::DEMOS ? SymbolsHeight() + 4 + row_height + 4 : 0;
			else if (where == MenuTab::DEMOS)
				buttons_height = demos_detached ? 0 : SymbolsHeight() + 4 + row_height + 4;
			else if (!tab_detached || where == MenuTab::SAVES)
				buttons_height = ButtonRows(OwnButtons(where, from)) * (row_height + 4);
			if (!controls_detached && !Beside())
				buttons_height += (buttons_height ? GAP - 2 : 0) + ButtonRows(COMMON_BUTTONS) * (row_height + 4);
			return (buttons_height ? GAP + buttons_height : 0) + 2 * GAP + 2 * line;
		};
		// All tabs have the same size, so the ones with fewer buttons have more room for their lists.
		const int most_buttons = std::max({ footer(MenuTab::CAMERAS, MenuPage::MAIN), footer(MenuTab::DEMOS, MenuPage::MAIN), footer(MenuTab::SAVES, MenuPage::MAIN) });
		const int room = canvas.height - canvas.top - 2 * GAP - header - most_buttons;
		int camera_rows = Clamp(room / row_height, 1, size.rows > 0 ? size.rows : MOST_ROWS);
		panel_others = header + most_buttons;
		if (!Beside())
			PlaceDetached(canvas);
		// On a small screen, the list gets shorter to have room for both. Others can be next to the menu.
		int wide = 0;
		for (const auto& piece : pieces)
			if (!Beside() && (piece.what == Piece::BLOCK || piece.area.width > canvas.width / 2))
				wide = std::max(wide, piece.area.height);
		if (wide > 0 && size.rows == 0) {
			constexpr int LEAST_ROWS = 6;
			camera_rows = Clamp((room - GAP - wide) / row_height, std::min(LEAST_ROWS, camera_rows), camera_rows);
		}
		const int height = header + camera_rows * row_height + most_buttons;

		const auto last_panel = panel;
		panel = { Beside() ? std::min(2 * GAP, canvas.width - width) : (canvas.width - width) / 2, (canvas.height - height) / 2, width, height };
		// With the shared look it starts on the left, and only moves for a picture that's there.
		if (picture && picture->width < canvas.width && !(Beside() && picture->x >= panel.x + width)) {
			const bool left = picture->x + picture->width / 2 < canvas.width / 2;
			panel.x = left ? canvas.width - width - GAP : GAP;
			const bool overlap = left ? picture->x + picture->width > panel.x : picture->x < panel.x + width;
			if (overlap)
				panel.y = picture->y + picture->height / 2 < canvas.height / 2 ? canvas.height - height - GAP : GAP;
		}
		if (resized.held && resized.menu) {
			PutResized(panel, panel_x, panel_y);
			moved = true;
		} else if (moved) {
			panel.x = PlaceAt(panel_x, canvas.width - width);
			panel.y = PlaceAt(panel_y, canvas.height - height);
		} else if (!Beside() && pieces.size() == 1 && pieces.front().what == Piece::BLOCK) {
			const auto& block = pieces.front().area;
			if (!moving_buttons && Overlap(panel, block))
				panel.y = block.y + block.height / 2 > canvas.height / 2 ? GAP : canvas.height - height - GAP;
		} else if (!Beside() && !pieces.empty()) {
			// It shouldn't run away from what the player moves.
			if (moving_buttons && last_panel.height == height)
				panel = last_panel;
			else
				FindRoom(canvas, picture);
		}
		// The bar for switching menus is at the top of the screen.
		panel.y = std::max(panel.y, canvas.top);
		title = { panel.x, panel.y, width, header };
		if (Beside())
			PlaceDetached(canvas);
		if (mouse_x < 0) {
			mouse_x = panel.x + panel.width / 2.0f;
			mouse_y = panel.y + panel.height / 2.0f;
		}

		// Nothing in the menu is under the pointer if there's none, or if the buttons are above it there.
		const float real_x = mouse_x, real_y = mouse_y;
		const bool held = dragged >= 0 || moving || seeking || scrolled;
		if (!Active() || (!held && (PointedPiece() || guide_area.Has(mouse_x, mouse_y))) || !drop.choices.empty() || resized.held)
			mouse_x = mouse_y = -1;

		canvas.Box(panel, SeeThrough(BACKGROUND, actions.MenuTransparency()), PANEL_RADIUS);
		if (canvas.styled) {
			const Area bar{ panel.x, panel.y, panel.width, title_bar };
			canvas.Box(bar, TITLE, PANEL_RADIUS);
			if (moving || title.Has(mouse_x, mouse_y))
				canvas.Box(bar, BUTTON, PANEL_RADIUS);
			canvas.Heading(panel.x + GAP + 2, panel.y + (title_bar - canvas.line) / 2, "Studio", WHITE);
			if (Beside()) {
				const std::string text = "Pinned menus";
				const int text_width = canvas.TextWidth(text) + 3 * GAP;
				// Left of the button that closes the menu.
				pinned_button = { panel.x + width - GAP - row_height - 4 - text_width, panel.y + 2, text_width, row_height };
				const bool hover = pinned_button.Has(mouse_x, mouse_y);
				canvas.Box(pinned_button, hover ? HOVER : BUTTON, RADIUS);
				canvas.Text(pinned_button.x + GAP, pinned_button.y + 4, text, WHITE);
				// An arrow down, as not all fonts have one.
				for (int i = 0; i < 4; ++i)
					canvas.Fill({ pinned_button.x + pinned_button.width - GAP - 7 + i, pinned_button.y + pinned_button.height / 2 - 2 + i, 7 - 2 * i, 1 }, GRAY);
			}
			canvas.Border(panel, EDGE, PANEL_RADIUS);
		} else {
			if (moving || title.Has(mouse_x, mouse_y))
				canvas.Fill(title, BUTTON);
			canvas.Fill({ panel.x, panel.y, panel.width, 2 }, ACCENT);
		}
		const int left = panel.x + GAP, inside = width - 2 * GAP;
		const int list_end = panel.y + height - footer(tab, page);
		DrawTabs(canvas, { left, panel.y + title_bar + GAP, inside, row_height });

		Area list{ left, panel.y + header, inside, list_end - panel.y - header };
		const bool shows_results = searching && !search.empty();
		actions_button = {};
		const bool cameras_tab = tab == MenuTab::CAMERAS || tab == MenuTab::PATH;
		if (Beside() && !shows_results && tab != MenuTab::OPTIONS && (tab != MenuTab::DEMOS || SelectedDemo())) {
			const int side = tab == MenuTab::DEMOS ? 0 : inside * 32 / 100;
			DrawHeader(canvas, { left, list.y, inside, row_height }, side);
			list.y += row_height + 4;
			list.height -= row_height + 4;
		}
		if (tab != MenuTab::DEMOS && !shows_results) {
			const int list_width = Beside() ? inside * 32 / 100 : inside * 3 / 10;
			const int all_rows = list.height / row_height;
			// The last rows are for these buttons.
			std::vector<MenuAction> below;
			if (has_more)
				below.push_back(MenuAction::SIMPLE);
			if (tab == MenuTab::OPTIONS)
				below.push_back(MenuAction::GUIDE);
			if (Beside() && cameras_tab)
				below.insert(below.begin(), MenuAction::ADD);
			if (all_rows <= static_cast<int>(below.size()) + 1)
				below.clear();
			name_list.rows = all_rows - static_cast<int>(below.size());
			name_list.area = { left, list.y, list_width, name_list.rows * row_height };
			DrawNames(canvas);
			for (size_t i = 0; i < below.size(); ++i) {
				const Area place{ left, list.y + (name_list.rows + static_cast<int>(i)) * row_height + 2, list_width, row_height - 2 };
				if (below[i] == MenuAction::ADD)
					DrawNewCamera(canvas, place);
				else
					DrawButton(canvas, below[i], place, small_buttons);
			}
			list.x += list_width + GAP;
			list.width -= list_width + GAP;
		} else {
			name_list.area = name_list.bar = {};
		}
		if (ShowsDemos() && !shows_results) {
			DrawHeadings(canvas, { list.x, list.y, list.width, row_height });
			list.y += row_height;
			list.height -= row_height;
		} else {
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
		buttons.clear();
		timeline = {};
		DrawButtons(canvas, { left, list_end + GAP, inside, 0 });
		// The corner that changes the size stays free.
		const int detach_width = DrawDetach(canvas, left + inside - GAP, panel.y + height - GAP - line) + GAP;

		const int bottom = panel.y + height - 2 * line - GAP;
		if (canvas.styled)
			canvas.Fill({ panel.x + 1, bottom - GAP / 2, panel.width - 2, 1 }, DIVIDER);
		if (typing) {
			const std::string label = "New name: ";
			canvas.Text(left, bottom, label, WHITE);
			canvas.Text(left + canvas.TextWidth(label), bottom, typed + "_", ACCENT);
			canvas.Text(left, bottom + line, !message.empty() ? message
				: naming == Naming::KIND ? "Enter saves the camera's settings as a preset, and Esc cancels." : naming == Naming::PRESET ? "Enter saves the preset, and Esc cancels."
				: naming == Naming::NEW_SAVE ? "Enter saves the cameras, and Esc cancels." : naming == Naming::NEW_MENU ? "Enter makes the menu, and Esc cancels." : "Enter renames it, and Esc cancels.", GRAY);
		} else {
			// The setting under the pointer, or otherwise the selected one.
			const auto over = std::find_if(rows.begin(), rows.end(), [&](const Row& row) { return points && row.area.Has(mouse_x, mouse_y); });
			const int shown = dragged >= 0 ? dragged : over != rows.end() ? over->setting : setting;
			const int lock = points && message.empty() ? LockUnderPointer() : -1;
			const bool on_camera = points && (tab == MenuTab::CAMERAS || tab == MenuTab::PATH) && name_list.area.Has(mouse_x, mouse_y)
				&& name_list.first + (static_cast<int>(mouse_y) - name_list.area.y) / row_height < static_cast<int>(cameras.size());
			const auto turn = HowToTurn();
			const bool help = message.empty() && shown < static_cast<int>(settings.size());
			const bool on_folder = shows_results && !results.empty() && results[found].what == Result::FOLDER;
			const auto text = ordering ? message : on_folder ? "Enter or a click opens or closes this folder, and Esc ends the search."
				: shows_results ? "Enter or a click shows where it is, and Esc ends the search."
				: searching ? "Type the name of a feature, an option or a keybind" + std::string(ShowsDemos() ? ", or of a demo." : ".")
				: !Active() && message.empty() ? "Hold " + KeyName(PointerKey()) + " to use the menu. A right click on a free place then keeps the pointer."
				: lock >= 0 ? actions.LockOf(lock) == MenuActions::Lock::LOCKED ? "This camera can't be moved or removed by accident. A click unlocks it."
					: "A click locks this camera, so that it can't be moved or removed by accident."
				: on_camera && message.empty() ? "Right click a camera for everything it can do." + (turn.empty() ? "" : " To turn the selected one, " + turn + ".")
				: help ? settings[shown].help : message;
			DrawWrapped(canvas, left, bottom, inside, text, message.empty() || searching ? GRAY : WHITE, detach_width ? detach_width + GAP : 0);
		}
		mouse_x = real_x;
		mouse_y = real_y;
		UnderGuide([&] { DrawDetached(canvas); });
		DrawGuide(canvas, picture);
		DrawDrop(canvas);
		DrawHelp(canvas);
		if (Active())
			DrawPointer(canvas);
	}
}
