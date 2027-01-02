// Works like the menu of the camera plugin, and has the shared look of the menus of plugins.

#include "menu.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <sstream>
#include <utility>

#include "HLSDK/public/keydefs.h"

namespace hli
{
	namespace
	{
		// The same sizes as in the Plugins menu.
		constexpr int TEXT_LEFT = 8, GAP = 6, BAR_WIDTH = 5, STRIP = 3, ROUND = 7, SWITCH_WIDTH = 30, CORNER = 16, EDGE_WIDTH = 6;

		int TitleHeight(const Canvas& canvas)
		{
			return canvas.line + 10;
		}

		int FooterHeight(const Canvas& canvas)
		{
			return 8 + 2 * canvas.line;
		}
		constexpr int LEAST_WIDTH = 480, LEAST_ROWS = 3;
		// Those of the Plugins and Presets menus.
		constexpr int DEFAULT_WIDTH = 650, DEFAULT_HEIGHT = 514, EDGE = 4, BUTTON_ROWS = 2, BUTTON_GAP = 4;
		constexpr float LEFT_SHARE = 0.49f; // As in the design.
		constexpr double HOLD_SECONDS = 0.8, MESSAGE_SECONDS = 5;
		constexpr size_t LONGEST_TEXT = 150;
		constexpr int SEARCH_LISTS = -1; // Where the menu remembers that the lists are from a search. Tabs start at 0.
		// For an action that shouldn't have a key.
		const char NO_KEY[] = "NONE";
		constexpr Action FIRST_BUTTON = Action::PICK;
		constexpr int BUTTON_COUNT = static_cast<int>(Action::COUNT) - static_cast<int>(FIRST_BUTTON);

		// In the order of the actions.
		const struct { const char* id; const char* name; const char* key; const char* help; } ACTIONS[] = {
			{ "", "", "", "" },
			{ "pointer", "Use the mouse and the keys", "ALT", "Turns the pointer off and on, to look around. With \"Keep the pointer on\" off, hold it to use the menu. Without a key, the menu always has the mouse and all keys." },
			{ "open", "Open and close the menu", "", "Works everywhere in the game. You can also use the console: bind F9 hli_menu" },
			{ "tab", "Next tab", "TAB", "Goes through the tabs." },
			{ "search", "Search", "I", "Finds monsters, settings and keys in all tabs." },
			{ "options", "Options", "O", "Opens the options, and goes back again." },
			{ "pick", "Pick in the level", "P", "Closes the menu until you press Esc. Click monsters in the level to track them, and right click them to stop that." },
			{ "track", "Track", "T", "Tracks the selected monster, or stops that. Everything that hlinspect shows about monsters is only for the tracked ones." },
			{ "leave_out", "Track type", "L", "Tracks all monsters with the type of the selected one, also the ones that appear later, or stops that." },
			{ "rename", "Rename", "N", "Gives the selected monster a name that is easier to find. An empty name brings back the old one." },
			{ "all", "Track all", "M", "Tracks all monsters, except for the ones that you hide then." },
			{ "stop", "Stop tracking all", "", "Only the names of the monsters stay, and what you hid for \"Track all\"." },
			{ "hide", "Hide everything", "H", "Hides everything that hlinspect draws in the level, and shows it again." },
			{ "keep_pointer", "Keep the pointer on", "K", "The menu has the pointer without holding a key, also when you open it. Opening the menu of another plugin then closes this one." },
		};
		static_assert(std::size(ACTIONS) == static_cast<size_t>(Action::COUNT), "every action needs its texts");

		// The same names as in the console.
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

		// The top left corner stays where it is.
		enum Edge { RIGHT = 1, BOTTOM = 2 };

		std::string LowerCase(std::string text)
		{
			for (auto& letter : text)
				letter = static_cast<char>(std::tolower(static_cast<unsigned char>(letter)));
			return text;
		}

		int Limit(int value, int min, int max)
		{
			return std::max(std::min(value, max), min);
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

		// Up to two lines, split between words.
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

		// The chosen keys, by the names of the actions.
		std::map<std::string, std::string> ReadKeys(const std::string& text)
		{
			std::map<std::string, std::string> keys;
			std::istringstream stream(text);
			for (std::string word; stream >> word;) {
				const auto equals = word.find('=');
				if (equals != std::string::npos && equals + 1 < word.size())
					keys[word.substr(0, equals)] = word.substr(equals + 1);
			}
			return keys;
		}

		std::string TwoNumbers(float a, float b)
		{
			char text[64];
			std::snprintf(text, sizeof(text), "%.4f %.4f", a, b);
			return text;
		}

		bool ReadTwo(const std::string& text, float& a, float& b)
		{
			return std::sscanf(text.c_str(), "%f %f", &a, &b) == 2 && std::isfinite(a) && std::isfinite(b);
		}

		bool CanFocus(const Row& row)
		{
			return row.change || row.types || row.set || row.kind == Row::Kind::KEY;
		}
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
		return std::string(1, static_cast<char>(std::toupper(key)));
	}

	bool IsFixed(int key)
	{
		const int fixed[] = { K_ESCAPE, K_ENTER, K_KP_ENTER, K_MOUSE1, K_MWHEELUP, K_MWHEELDOWN, K_UPARROW, K_DOWNARROW, K_LEFTARROW,
			K_RIGHTARROW, K_KP_UPARROW, K_KP_DOWNARROW, K_KP_LEFTARROW, K_KP_RIGHTARROW, K_PGUP, K_PGDN, K_KP_PGUP, K_KP_PGDN };
		return std::find(std::begin(fixed), std::end(fixed), key) != std::end(fixed);
	}

	bool SameName(const std::string& a, const std::string& b)
	{
		return LowerCase(a) == LowerCase(b);
	}

	const char* ActionName(Action action)
	{
		return ACTIONS[static_cast<int>(action)].name;
	}

	const char* ActionHelp(Action action)
	{
		return ACTIONS[static_cast<int>(action)].help;
	}

	std::string Fit(Canvas& canvas, std::string text, int width)
	{
		if (canvas.TextWidth(text) <= width)
			return text;
		while (!text.empty() && canvas.TextWidth(text + "...") > width)
			Erase(text);
		return text + "...";
	}

	// Lists.

	void Menu::List::Scroll(int new_first)
	{
		first = Limit(new_first, 0, std::max(static_cast<int>(rows.size()) - count, 0));
	}

	void Menu::List::Show(int row)
	{
		// The header above it is good to see too.
		if (row <= first)
			Scroll(row - 1);
		else if (row >= first + count)
			Scroll(row - count + 1);
	}

	Area Menu::List::Bar() const
	{
		return { area.x + area.width - 2 * BAR_WIDTH, area.y, 2 * BAR_WIDTH, area.height };
	}

	int Menu::List::RowAt(float x, float y, int row_height) const
	{
		if (!area.Has(x, y) || (static_cast<int>(rows.size()) > count && Bar().Has(x, y)))
			return -1;
		const int row = first + static_cast<int>(y - area.y) / row_height;
		return row < static_cast<int>(rows.size()) && row < first + count ? row : -1;
	}

	Area Menu::List::RowArea(int row, int row_height) const
	{
		const int bar = static_cast<int>(rows.size()) > count ? 2 * BAR_WIDTH + 2 : 0;
		return { area.x, area.y + (row - first) * row_height, area.width - bar, row_height };
	}

	Area Menu::List::SliderArea(int row, int row_height) const
	{
		const auto whole = RowArea(row, row_height);
		const int width = whole.width * 2 / 5;
		return { whole.x + whole.width - width - GAP / 2, whole.y, width, whole.height };
	}

	// Input.

	void Menu::StopInput()
	{
		drag = Drag::NONE;
		typing = {};
		searching = false;
		choosing = Action::NONE;
		escape_since = -1;
		choices.clear();
	}

	void Menu::Open()
	{
		StopInput();
		open = true;
		focus_shown = false;
		message.clear();
		spots.clear();
		ReadLists();
	}

	void Menu::Close()
	{
		StopInput();
		open = false;
	}

	void Menu::ShowTab(int new_tab)
	{
		StopInput();
		if (kept.erase(SEARCH_LISTS))
			lists = kept[tab];
		if (tab != new_tab) {
			kept[tab] = lists;
			lists = kept[new_tab];
		}
		tab = new_tab;
		focused_list = 0;
		focus_shown = false;
		ReadLists();
	}

	void Menu::ScrollToTop(bool only_second)
	{
		for (size_t i = only_second ? 1 : 0; i < lists.size(); ++i) {
			lists[i].first = 0;
			lists[i].focus = -1;
		}
	}

	void Menu::ShowSelected()
	{
		ReadLists();
		for (size_t i = 0; !lists.empty() && i < lists[0].rows.size(); ++i)
			if (lists[0].rows[i].selected) {
				lists[0].focus = static_cast<int>(i);
				lists[0].Show(static_cast<int>(i));
			}
	}

	void Menu::SetScreen(int width, int height)
	{
		screen_width = width;
		screen_height = height;
	}

	void Menu::Tell(const std::string& text)
	{
		message = text;
		message_time = host.Time();
	}

	void Menu::Point(bool on)
	{
		pointing = on;
		if (mouse_x < 0)
			PutPointer(panel.x + panel.width / 2.0f, panel.y + panel.height / 2.0f);
		if (!on && (drag == Drag::MOVE || drag == Drag::SIZE))
			KeyUp(K_MOUSE1);
		if (!on) {
			drag = Drag::NONE;
			choices.clear();
		}
	}

	void Menu::PutPointer(float x, float y)
	{
		mouse_x = std::min(std::max(x, 0.0f), screen_width - 1.0f);
		mouse_y = std::min(std::max(y, 0.0f), screen_height - 1.0f);
	}

	void Menu::MoveTo(float x, float y)
	{
		if (x == mouse_x && y == mouse_y)
			return;
		PutPointer(x, y);
		focus_shown = false;
		if (drag == Drag::SLIDER)
			Slide();
	}

	bool Menu::PointsBeside() const
	{
		return pointing && drag == Drag::NONE && !(open && (panel.Has(mouse_x, mouse_y) || EdgesAtPointer() || !choices.empty()));
	}

	std::string Menu::KeyOf(Action action)
	{
		const auto& known = ACTIONS[static_cast<int>(action)];
		const auto keys = ReadKeys(host.Keys());
		const auto chosen = keys.find(known.id);
		return chosen == keys.end() ? known.key : chosen->second == NO_KEY ? "" : chosen->second;
	}

	void Menu::SetKey(Action action, const std::string& key)
	{
		// Another one that has it gets the old key of this one.
		const auto old = KeyOf(action);
		auto keys = ReadKeys(host.Keys());
		for (int i = 1; i < static_cast<int>(Action::COUNT); ++i)
			if (static_cast<Action>(i) != action && !key.empty() && SameName(KeyOf(static_cast<Action>(i)), key)) {
				keys[ACTIONS[i].id] = old.empty() ? NO_KEY : old;
				Tell(std::string("\"") + ACTIONS[i].name + (old.empty() ? "\" had this key, and has none now." : "\" had this key, and has " + old + " now."));
			}
		keys[ACTIONS[static_cast<int>(action)].id] = key.empty() ? NO_KEY : key;
		std::string text;
		for (const auto& one : keys)
			text += (text.empty() ? "" : " ") + one.first + "=" + one.second;
		host.SetKeys(text);
	}

	bool Menu::Is(int key, Action action)
	{
		const auto name = KeyName(key);
		return !name.empty() && SameName(name, KeyOf(action));
	}

	void Menu::TypeText(const std::string& text)
	{
		auto& typed = searching ? query : typing.text;
		if (text == "\"" || text.empty() || typed.size() + text.size() > LONGEST_TEXT)
			return;
		typed += text;
		if (searching)
			ReadLists();
	}

	void Menu::Type(const Row& row)
	{
		StopInput();
		typing.row = row.text;
		typing.text = row.typed_first;
		typing.done = row.types;
		// It has to be on the screen.
		for (auto& list : lists)
			for (size_t i = 0; i < list.rows.size(); ++i)
				if (list.rows[i].types && list.rows[i].text == row.text)
					list.Show(static_cast<int>(i));
	}

	void Menu::Do(Action action)
	{
		switch (action) {
		case Action::NEXT_TAB:
			ShowTab((tab + 1) % static_cast<int>(host.Tabs().size()));
			return;
		case Action::SEARCH:
			StopInput();
			searching = true;
			query.clear();
			focused_list = 0;
			ReadLists();
			return;
		case Action::OPTIONS: {
			const int options = static_cast<int>(host.Tabs().size()) - 1;
			if (tab != options)
				tab_before_options = tab;
			ShowTab(tab == options ? tab_before_options : options);
			return;
		}
		case Action::RENAME:
			if (!host.Enabled(action))
				break;
			host.Run(action);
			ReadLists();
			// The details are in the last list.
			for (auto list = lists.rbegin(); list != lists.rend(); ++list)
				for (const auto& row : list->rows)
					if (row.types) {
						Type(Row(row));
						return;
					}
			return;
		default:
			if (host.Enabled(action)) {
				const auto text = host.Run(action);
				if (!text.empty())
					Tell(text);
				return;
			}
		}
		Tell("Select a monster first.");
	}

	void Menu::ClickRow(const Row& clicked, bool forward)
	{
		// The row can be made again while its function runs.
		const Row row = clicked;
		if (row.kind == Row::Kind::KEY && forward) {
			StopInput();
			choosing = row.action;
		} else if (row.types && forward) {
			Type(row);
		} else if (row.change) {
			row.change(forward);
		}
		if (open)
			ReadLists();
	}

	void Menu::Click()
	{
		if (!choices.empty()) {
			const auto shown = std::exchange(choices, {});
			const int at = static_cast<int>(mouse_y - dropdown_area.y) / row_height;
			if (dropdown_area.Has(mouse_x, mouse_y) && at < static_cast<int>(shown.size()))
				shown[at].run();
			if (open)
				ReadLists();
			return;
		}
		// Clicking somewhere else ends typing. The results of a search are still there for this click.
		typing = {};
		choosing = Action::NONE;
		if (const int edges = EdgesAtPointer()) {
			drag = Drag::SIZE;
			drag_edges = edges;
			drag_start = panel;
			drag_x = mouse_x;
			drag_y = mouse_y;
			return;
		}
		for (auto it = spots.rbegin(); it != spots.rend(); ++it)
			if (it->area.Has(mouse_x, mouse_y)) {
				const auto click = it->click;
				if (click)
					click();
				return;
			}
		for (size_t i = 0; i < lists.size(); ++i) {
			auto& list = lists[i];
			if (static_cast<int>(list.rows.size()) > list.count && list.Bar().Has(mouse_x, mouse_y)) {
				drag = Drag::BAR;
				drag_list = static_cast<int>(i);
				drag_y = mouse_y;
				drag_row = list.first;
				return;
			}
			const int row = list.RowAt(mouse_x, mouse_y, row_height);
			if (row < 0)
				continue;
			focused_list = static_cast<int>(i);
			list.focus = row;
			if (list.rows[row].set) {
				drag = Drag::SLIDER;
				drag_list = static_cast<int>(i);
				drag_row = row;
				// The name is only for reading.
				if (list.SliderArea(row, row_height).Has(mouse_x, mouse_y))
					Slide();
				else
					drag = Drag::NONE;
				return;
			}
			ClickRow(list.rows[row], true);
			return;
		}
	}

	bool Menu::RightClick()
	{
		if (!pointing || !open)
			return false;
		if (!choices.empty()) {
			choices.clear();
			return true;
		}
		for (size_t i = 0; i < lists.size(); ++i) {
			const int row = lists[i].RowAt(mouse_x, mouse_y, row_height);
			if (row < 0)
				continue;
			const Row clicked = lists[i].rows[row];
			if (!clicked.choices.empty()) {
				// What is chosen is for this one, so the player sees which one it is.
				if (clicked.follows)
					ClickRow(clicked, true);
				choices = clicked.choices;
				choices_x = mouse_x;
				choices_y = mouse_y;
				return true;
			}
			if (!clicked.change || clicked.follows)
				return false;
			ClickRow(clicked, false);
			return true;
		}
		return false;
	}

	void Menu::Slide()
	{
		if (drag_list >= static_cast<int>(lists.size()) || drag_row >= static_cast<int>(lists[drag_list].rows.size()))
			return;
		const Row row = lists[drag_list].rows[drag_row];
		if (!row.set)
			return;
		const auto area = lists[drag_list].SliderArea(drag_row, row_height);
		const float part = std::min(std::max((mouse_x - area.x) / std::max(area.width - 1, 1), 0.0f), 1.0f);
		row.set(std::min(row.min + std::round(part * (row.max - row.min) / row.step) * row.step, row.max));
		ReadLists();
	}

	void Menu::MoveFocus(int rows)
	{
		if (focused_list >= static_cast<int>(lists.size()))
			return;
		auto& list = lists[focused_list];
		const int count = static_cast<int>(list.rows.size()), direction = rows > 0 ? 1 : -1;
		int at = list.focus;
		const bool any_selected = std::any_of(list.rows.begin(), list.rows.end(), [](const Row& row) { return row.selected; });
		// It starts at the selected one, which can be at another place by now.
		if (at < 0 || at >= count || (!std::exchange(focus_shown, true) && any_selected))
			at = static_cast<int>(std::find_if(list.rows.begin(), list.rows.end(), [](const Row& row) { return row.selected; }) - list.rows.begin());
		if (at == count)
			at = direction > 0 ? -1 : count;
		focus_shown = true;
		int found = -1;
		for (int left = std::abs(rows); at + direction >= 0 && at + direction < count && left > 0;) {
			at += direction;
			if (!CanFocus(list.rows[at]))
				continue;
			found = at;
			--left;
		}
		if (found < 0) {
			// There can still be something to read.
			list.Scroll(list.first + direction);
			return;
		}
		list.focus = found;
		list.Show(found);
		if (list.rows[found].follows && !searching)
			ClickRow(list.rows[found], true);
	}

	void Menu::ChangeFocused(int direction, bool enter)
	{
		if (focused_list >= static_cast<int>(lists.size()))
			return;
		focus_shown = true;
		auto& list = lists[focused_list];
		const Row* row = list.focus >= 0 && list.focus < static_cast<int>(list.rows.size()) ? &list.rows[list.focus] : nullptr;
		if (row && row->set && !enter) {
			const auto set = row->set;
			set(std::min(std::max(row->number + direction * row->step, row->min), row->max));
			ReadLists();
			return;
		}
		if (row && (enter || (row->change && !row->follows && !searching))) {
			ClickRow(*row, direction > 0);
			return;
		}
		// Otherwise left and right go to the other list.
		focused_list = Limit(focused_list + (enter ? 0 : direction), 0, static_cast<int>(lists.size()) - 1);
		if (lists[focused_list].focus < 0)
			MoveFocus(1);
	}

	void Menu::GoTo(int new_tab, int list, int row)
	{
		ShowTab(new_tab);
		if (list >= static_cast<int>(lists.size()) || row >= static_cast<int>(lists[list].rows.size()))
			return;
		focused_list = list;
		lists[list].focus = row;
		// The size of the list isn't known if the tab was never open.
		if (lists[list].count == 0)
			lists[list].count = 1;
		lists[list].Show(row);
		focus_shown = true;
		if (lists[list].rows[row].follows)
			ClickRow(lists[list].rows[row], true);
	}

	Lists Menu::Results()
	{
		Lists results(1);
		const auto wanted = LowerCase(query);
		results[0].push_back({ Row::Kind::HEADER, wanted.empty() ? "Type a part of a name" : "Results" });
		const auto tabs = host.Tabs();
		for (int i = 0; i < static_cast<int>(tabs.size()) && !wanted.empty(); ++i) {
			const auto all = host.Rows(i);
			for (int list = 0; list < static_cast<int>(all.size()); ++list)
				for (int at = 0; at < static_cast<int>(all[list].size()); ++at) {
					const auto& row = all[list][at];
					if (!CanFocus(row) || (LowerCase(row.text).find(wanted) == std::string::npos
						&& !(row.kind == Row::Kind::KEY && LowerCase(row.value) == wanted)))
						continue;
					Row result;
					result.text = tabs[i] + ": " + row.text.substr(std::min(row.text.find_first_not_of(' '), row.text.size()));
					result.value = row.value;
					result.value_color = row.value_color;
					result.help = row.help;
					result.change = [this, i, list, at](bool) { GoTo(i, list, at); };
					results[0].push_back(result);
				}
		}
		if (results[0].size() == 1 && !wanted.empty())
			results[0].push_back({ Row::Kind::FACT, "Nothing has this name." });
		return results;
	}

	void Menu::ReadLists()
	{
		auto rows = searching ? Results() : host.Rows(tab);
		// A search has its own list, and the ones of the tab stay where they are.
		if (searching && !kept.count(SEARCH_LISTS)) {
			kept[SEARCH_LISTS] = {};
			kept[tab] = std::exchange(lists, {});
		} else if (!searching && kept.erase(SEARCH_LISTS)) {
			lists = kept[tab];
		}
		lists.resize(rows.size());
		for (size_t i = 0; i < rows.size(); ++i) {
			lists[i].rows = std::move(rows[i]);
			lists[i].Scroll(lists[i].first);
			if (lists[i].focus >= static_cast<int>(lists[i].rows.size()))
				lists[i].focus = -1;
		}
		focused_list = Limit(focused_list, 0, std::max(static_cast<int>(lists.size()) - 1, 0));
	}

	void Menu::ChooseKey(int key)
	{
		if (key == K_ESCAPE) {
			// Holding it removes the key.
			if (escape_since < 0)
				escape_since = host.Time();
			return;
		}
		if (key == K_MOUSE1) {
			Click();
			return;
		}
		const auto name = KeyName(key);
		if (name.empty() || IsFixed(key)) {
			Tell("The menu needs this key for something else.");
			return;
		}
		SetKey(std::exchange(choosing, Action::NONE), name);
		ReadLists();
	}

	void Menu::KeyDown(int key, bool shift)
	{
		if (!open)
			return;
		message.clear();
		if (ChoosingKey()) {
			ChooseKey(key);
			return;
		}
		const bool enter = key == K_ENTER || key == K_KP_ENTER;
		if (key == K_MOUSE1) {
			Click();
			return;
		}
		if (key == K_MWHEELUP || key == K_MWHEELDOWN) {
			constexpr int ROWS = 3;
			for (auto& list : lists)
				if (list.area.Has(mouse_x, mouse_y) && choices.empty())
					list.Scroll(list.first + (key == K_MWHEELUP ? -ROWS : ROWS));
			return;
		}
		if (!choices.empty()) {
			choices.clear();
			return;
		}
		if (key == K_ESCAPE) {
			if (typing.done || searching) {
				StopInput();
				ReadLists();
			} else {
				Close();
			}
			return;
		}
		if (typing.done) {
			if (enter) {
				const auto done = std::exchange(typing, {});
				done.done(done.text);
				ReadLists();
			} else if (key == K_BACKSPACE) {
				Erase(typing.text);
			} else if (!system_typing) {
				if (const char letter = Letter(key, shift))
					TypeText(std::string(1, letter));
			}
			return;
		}
		// The arrows are for the list under the pointer, if it's over one.
		for (size_t i = 0; pointing && !focus_shown && i < lists.size(); ++i)
			if (lists[i].area.Has(mouse_x, mouse_y))
				focused_list = static_cast<int>(i);
		const int page = focused_list < static_cast<int>(lists.size()) ? std::max(lists[focused_list].count - 1, 1) : 1;
		switch (key) {
		case K_UPARROW: case K_KP_UPARROW: MoveFocus(-1); return;
		case K_DOWNARROW: case K_KP_DOWNARROW: MoveFocus(1); return;
		case K_PGUP: case K_KP_PGUP: MoveFocus(-page); return;
		case K_PGDN: case K_KP_PGDN: MoveFocus(page); return;
		case K_LEFTARROW: case K_KP_LEFTARROW: ChangeFocused(-1, false); return;
		case K_RIGHTARROW: case K_KP_RIGHTARROW: ChangeFocused(1, false); return;
		}
		if (enter) {
			// The first result is the most likely one.
			if (searching && !lists.empty() && lists[0].focus < 1)
				lists[0].focus = 1;
			ChangeFocused(1, true);
			return;
		}
		if (searching) {
			if (key == K_BACKSPACE) {
				Erase(query);
				ReadLists();
			} else if (!system_typing) {
				if (const char letter = Letter(key, shift))
					TypeText(std::string(1, letter));
			}
			return;
		}
		for (int i = 1; i < static_cast<int>(Action::COUNT); ++i) {
			const auto action = static_cast<Action>(i);
			if (action != Action::POINTER && action != Action::OPEN && Is(key, action)) {
				Do(action);
				if (open)
					ReadLists();
				return;
			}
		}
	}

	void Menu::KeyUp(int key)
	{
		if (key == K_ESCAPE && ChoosingKey() && escape_since >= 0) {
			choosing = Action::NONE;
			escape_since = -1;
		}
		if (key != K_MOUSE1)
			return;
		const auto was = std::exchange(drag, Drag::NONE);
		if (was == Drag::MOVE || was == Drag::SIZE) {
			// Parts of the free room, so that it's at the same place with another resolution.
			const auto part = [](int place, int room) { return room > 0 ? static_cast<float>(place) / room : 0; };
			if (mouse_x != drag_x || mouse_y != drag_y)
				host.SetPosition(TwoNumbers(part(panel.x, screen_width - panel.width), part(panel.y - screen_top, screen_height - screen_top - panel.height)));
			ReadLists();
		}
	}

	bool Menu::Uses(int key)
	{
		if (!open)
			return false;
		if (Typing() || IsFixed(key))
			return true;
		for (int i = 1; i < static_cast<int>(Action::COUNT); ++i)
			if (static_cast<Action>(i) != Action::OPEN && Is(key, static_cast<Action>(i)))
				return true;
		return false;
	}

	// Drawing.

	int Menu::EdgesAtPointer() const
	{
		if (!pointing || !open)
			return 0;
		const float right = static_cast<float>(panel.x + panel.width), bottom = static_cast<float>(panel.y + panel.height);
		if (mouse_x >= right - CORNER && mouse_x < right + 2 && mouse_y >= bottom - CORNER && mouse_y < bottom + 2)
			return RIGHT | BOTTOM;
		if (mouse_x >= right - EDGE_WIDTH / 2 && mouse_x < right + EDGE_WIDTH / 2 && mouse_y >= panel.y && mouse_y < bottom)
			return RIGHT;
		if (mouse_y >= bottom - EDGE_WIDTH / 2 && mouse_y < bottom + EDGE_WIDTH / 2 && mouse_x >= panel.x && mouse_x < right)
			return BOTTOM;
		return 0;
	}

	void Menu::Resize()
	{
		const float right = mouse_x - drag_x, down = mouse_y - drag_y;
		if (right == 0 && down == 0)
			return;
		const float width = drag_start.width + (drag_edges & RIGHT ? right : 0);
		const float height = drag_start.height + (drag_edges & BOTTOM ? down : 0);
		host.SetSize(TwoNumbers(std::max(width, static_cast<float>(LEAST_WIDTH)) / row_height,
			std::max(std::round((height - other_height) / row_height), static_cast<float>(LEAST_ROWS))));
	}

	void Menu::Place(Canvas& canvas, int buttons_height)
	{
		// The title, the tabs, the buttons and the footer with help are always there.
		other_height = TitleHeight(canvas) + GAP + row_height + GAP + buttons_height + GAP + FooterHeight(canvas);
		// The part of the screen below the bar for switching menus.
		screen_top = std::min(std::max(canvas.top, 0), canvas.height - 1);
		const int below = canvas.height - screen_top;
		float wide = 0, rows = 0, x = 0, y = 0;
		const bool sized = ReadTwo(host.Size(), wide, rows);
		if (!sized) {
			wide = static_cast<float>(DEFAULT_WIDTH) / row_height;
			rows = static_cast<float>((DEFAULT_HEIGHT - other_height) / row_height);
		}
		const int most_rows = std::max((below - other_height) / row_height, 1);
		panel.width = Limit(static_cast<int>(std::lround(std::min(wide, 1000.0f) * row_height)), std::min(LEAST_WIDTH, canvas.width), canvas.width);
		panel.height = other_height + Limit(static_cast<int>(std::min(rows, 1000.0f)), std::min(LEAST_ROWS, most_rows), most_rows) * row_height;

		// Exactly as high as the others, with what doesn't fill a row left empty.
		if (!sized)
			panel.height = Limit(DEFAULT_HEIGHT, panel.height, std::max(below - 2 * EDGE, panel.height));

		const int room_x = std::max(canvas.width - panel.width, 0), room_y = std::max(below - panel.height, 0);
		if (drag == Drag::MOVE) {
			panel.x = static_cast<int>(drag_start.x + mouse_x - drag_x);
			panel.y = static_cast<int>(drag_start.y + mouse_y - drag_y);
		} else if (drag == Drag::SIZE) {
			panel.x = drag_start.x;
			panel.y = drag_start.y;
		} else if (ReadTwo(host.Position(), x, y)) {
			panel.x = static_cast<int>(std::lround(std::min(std::max(x, 0.0f), 1.0f) * room_x));
			panel.y = screen_top + static_cast<int>(std::lround(std::min(std::max(y, 0.0f), 1.0f) * room_y));
		} else {
			panel.x = static_cast<int>(std::lround(0.03f * room_x));
			panel.y = screen_top + static_cast<int>(std::lround(0.15f * room_y));
		}
		panel.x = Limit(panel.x, 0, room_x);
		panel.y = Limit(panel.y, screen_top, screen_top + room_y);
	}

	std::string Menu::KeyText(Action action)
	{
		const auto key = KeyOf(action);
		if (key.empty())
			return "";
		for (const auto& other : host.PlayerKeys())
			if (SameName(key, other))
				return "";
		return key;
	}

	void Menu::DrawRow(Canvas& canvas, const Row& row, const Area& area, bool hovered, bool focused)
	{
		const int text_y = area.y + (row_height - canvas.line) / 2;
		if (row.kind == Row::Kind::HEADER) {
			canvas.Fill({ area.x, area.y + 1, area.width, area.height - 2 }, CATEGORY);
			canvas.Text(area.x + GAP, text_y, Fit(canvas, row.text, area.width - 2 * GAP), ACCENT, true);
			return;
		}
		const Area inside{ area.x, area.y, area.width, area.height - 1 };
		if (row.selected) {
			canvas.Fill(inside, SELECTED);
			canvas.Fill({ inside.x, inside.y, STRIP, inside.height }, ACCENT);
		}
		if ((hovered || focused) && CanFocus(row) && !row.selected)
			canvas.Fill(inside, HOVER);
		canvas.Fill({ area.x, area.y + area.height - 1, area.width, 1 }, { DIVIDER.r, DIVIDER.g, DIVIDER.b, 0.5f });

		const bool types = typing.done && row.types && row.text == typing.row, chooses = row.kind == Row::Kind::KEY && ChoosingKey() && row.action == choosing;
		auto typed = typing.text + "_";
		// The end is where the player types.
		if (types && canvas.TextWidth(typed) > area.width / 2 - GAP) {
			while (!typed.empty() && canvas.TextWidth("..." + typed) > area.width / 2 - GAP)
				typed.erase(0, 1);
			typed = "..." + typed;
		}
		std::string value = types ? typed : chooses ? "press a key" : row.value;
		const auto& color = !row.available ? DISABLED : *row.color;
		const auto& value_color = types || chooses ? ACCENT : !row.available ? DISABLED : *row.value_color;
		int room = area.width - GAP;
		if (row.set) {
			const int width = area.width * 2 / 5, right = area.x + area.width - GAP / 2;
			const float part = row.max > row.min ? std::min(std::max((row.number - row.min) / (row.max - row.min), 0.0f), 1.0f) : 0;
			// The value is right of the track.
			const int number = canvas.TextWidth("100%") + GAP, track = std::max(width - number, 1), middle = area.y + area.height / 2;
			const auto& fill = row.available ? ACCENT : DISABLED;
			canvas.Fill({ right - width, middle - 3, track, 6 }, CONTROL, 4);
			canvas.Fill({ right - width, middle - 3, static_cast<int>(track * part), 6 }, fill, 4);
			canvas.Circle(right - width + static_cast<int>(track * part), middle, 14, fill);
			canvas.Text(right - canvas.TextWidth(value), text_y, value, value_color);
			room -= width + GAP;
		} else if (row.toggle) {
			const int left = area.x + area.width - SWITCH_WIDTH - GAP / 2, middle = area.y + area.height / 2;
			canvas.Fill({ left, middle - 8, SWITCH_WIDTH, 16 }, !row.on ? SWITCH_OFF : row.available ? ACCENT : DISABLED, 8);
			canvas.Circle(left + (row.on ? SWITCH_WIDTH - 8 : 8), middle, 10, row.on ? ON_ACCENT : WHITE);
			room -= SWITCH_WIDTH + GAP;
		} else if (!value.empty()) {
			// The name on the left is more important, but the value gets at least a half.
			value = Fit(canvas, value, std::max(area.width - canvas.TextWidth(row.text) - 2 * GAP, area.width / 2 - GAP));
			const int width = canvas.TextWidth(value);
			if (row.press) {
				const Area spot{ area.x + area.width - width - GAP, area.y, width + GAP, area.height - 1 };
				canvas.Fill({ spot.x, spot.y + 2, spot.width, spot.height - 3 }, hovered && spot.Has(mouse_x, mouse_y) ? BUTTON_HOVER : CONTROL, 4);
				const auto press = row.press;
				spots.push_back({ spot, [this, press] { press(); if (open) ReadLists(); }, row.press_help });
			}
			canvas.Text(area.x + area.width - width - GAP / 2, text_y, value, value_color);
			room -= width + GAP;
		}
		canvas.Text(area.x + TEXT_LEFT, text_y, Fit(canvas, row.text, room - TEXT_LEFT + GAP / 2), color);
	}

	void Menu::DrawList(Canvas& canvas, size_t number)
	{
		auto& list = lists[number];
		const int hovered = pointing && !focus_shown && drag == Drag::NONE && choices.empty() ? list.RowAt(mouse_x, mouse_y, row_height) : -1;
		const int size = static_cast<int>(list.rows.size());
		for (int i = list.first; i < size && i < list.first + list.count; ++i)
			DrawRow(canvas, list.rows[i], list.RowArea(i, row_height), i == hovered || (drag == Drag::SLIDER && drag_list == static_cast<int>(number) && drag_row == i),
				focus_shown && focused_list == static_cast<int>(number) && i == list.focus);
		if (size <= list.count)
			return;
		const auto bar = list.Bar();
		const int length = std::max(bar.height * list.count / size, 12), x = bar.x + bar.width - BAR_WIDTH - 1;
		canvas.Fill({ x, bar.y, BAR_WIDTH, bar.height }, CONTROL);
		canvas.Fill({ x, bar.y + (bar.height - length) * list.first / (size - list.count), BAR_WIDTH, length },
			(pointing && bar.Has(mouse_x, mouse_y)) || drag == Drag::BAR ? ACCENT : GRAY);
	}

	void Menu::DrawButton(Canvas& canvas, const Area& area, Action action, bool important)
	{
		const bool enabled = host.Enabled(action), on = host.IsOn(action);
		const bool hovered = enabled && pointing && choices.empty() && area.Has(mouse_x, mouse_y);
		const Color light{ ACCENT.r + (WHITE.r - ACCENT.r) * 0.12f, ACCENT.g + (WHITE.g - ACCENT.g) * 0.12f, ACCENT.b + (WHITE.b - ACCENT.b) * 0.12f, 1 };
		const bool main = important && enabled;
		canvas.Fill(area, main ? (hovered ? light : ACCENT) : hovered ? BUTTON_HOVER : on ? SELECTED : CONTROL, 4);
		const auto key = KeyText(action);
		const auto& color = !enabled ? DISABLED : main ? ON_ACCENT : on ? ACCENT : WHITE;
		const int y = area.y + (area.height - canvas.line) / 2;
		// The name is in the middle, or on the left with the small key on the right.
		if (key.empty()) {
			const auto name = Fit(canvas, ActionName(action), area.width - GAP);
			canvas.Text(area.x + (area.width - canvas.TextWidth(name)) / 2, y, name, color, main);
		} else {
			const int key_width = canvas.SmallTextWidth(key);
			canvas.Text(area.x + 8, y, Fit(canvas, ActionName(action), area.width - key_width - 18), color, main);
			// The keys are darker while they are for the player.
			canvas.SmallText(area.x + area.width - key_width - 8, y, key, main ? ON_ACCENT : enabled && (pointing || !host.KeysNeedPointer()) ? GRAY : DISABLED);
		}
		spots.push_back({ area, [this, action] { Do(action); if (open) ReadLists(); }, ActionHelp(action) });
	}

	void Menu::DrawChoices(Canvas& canvas)
	{
		if (choices.empty())
			return;
		int width = 0;
		for (const auto& choice : choices)
			width = std::max(width, canvas.TextWidth(choice.text) + 2 * GAP);
		const int height = static_cast<int>(choices.size()) * row_height;
		dropdown_area = { Limit(static_cast<int>(choices_x), 0, std::max(canvas.width - width, 0)), Limit(static_cast<int>(choices_y), screen_top, std::max(canvas.height - height, screen_top)), width, height };
		auto surface = BACKGROUND;
		surface.a = 1;
		canvas.Fill(dropdown_area, surface, 4);
		for (size_t i = 0; i < choices.size(); ++i) {
			const Area row{ dropdown_area.x, dropdown_area.y + static_cast<int>(i) * row_height, width, row_height };
			if (row.Has(mouse_x, mouse_y))
				canvas.Fill(row, HOVER);
			canvas.Text(row.x + GAP, row.y + (row_height - canvas.line) / 2, choices[i].text, WHITE);
		}
		canvas.Border(dropdown_area, BORDER, 4);
	}

	std::string Menu::Hint() const
	{
		if (ChoosingKey())
			return "Press the new key. Esc keeps the old one, and holding Esc removes the key.";
		if (typing.done)
			return "Type the new name and press Enter. Esc keeps the old one.";
		for (auto it = spots.rbegin(); pointing && !focus_shown && it != spots.rend(); ++it)
			if (it->area.Has(mouse_x, mouse_y) && !it->help.empty())
				return it->help;
		for (size_t i = 0; i < lists.size(); ++i) {
			const int row = focus_shown ? (static_cast<int>(i) == focused_list ? lists[i].focus : -1) : pointing ? lists[i].RowAt(mouse_x, mouse_y, row_height) : -1;
			if (row >= 0 && row < static_cast<int>(lists[i].rows.size()) && !lists[i].rows[row].help.empty())
				return lists[i].rows[row].help;
		}
		return "";
	}

	void Menu::Draw(Canvas& canvas)
	{
		if (!open)
			return;
		SetScreen(canvas.width, canvas.height);
		row_height = canvas.row;
		if (choosing != Action::NONE && escape_since >= 0 && host.Time() - escape_since >= HOLD_SECONDS) {
			SetKey(std::exchange(choosing, Action::NONE), "");
			escape_since = -1;
		}
		if (drag == Drag::SIZE)
			Resize();
		if (drag == Drag::BAR && drag_list < static_cast<int>(lists.size())) {
			auto& list = lists[drag_list];
			const int size = static_cast<int>(list.rows.size()), length = std::max(list.area.height * list.count / std::max(size, 1), 12);
			list.Scroll(drag_row + static_cast<int>(std::lround((mouse_y - drag_y) * (size - list.count) / std::max(list.area.height - length, 1))));
		}
		ReadLists();

		// The buttons are at the bottom of the two columns. Only the tab with the monsters has them, but the room is counted
		// for every tab, so that the window keeps its size.
		const int buttons_height = BUTTON_ROWS * (row_height + BUTTON_GAP);
		Place(canvas, buttons_height);
		spots.clear();

		canvas.Fill(panel, BACKGROUND, ROUND);

		// The top.
		const Area top{ panel.x, panel.y, panel.width, TitleHeight(canvas) };
		const int text_down = (row_height - canvas.line) / 2;
		canvas.Fill(top, TITLE, ROUND);
		canvas.Text(top.x + 10, top.y + (top.height - canvas.line) / 2, "HLinspect", WHITE, true);
		spots.push_back({ top, [this] {
			drag = Drag::MOVE;
			drag_start = panel;
			drag_x = mouse_x;
			drag_y = mouse_y;
		}, "Drag this to move the menu." });
		const auto button = [&](const Area& area, const std::string& text, bool on, const std::function<void()>& click, const std::string& help) {
			const bool hovered = pointing && choices.empty() && area.Has(mouse_x, mouse_y);
			canvas.Fill(area, on ? TAB : hovered ? BUTTON_HOVER : CONTROL, 4);
			canvas.Text(area.x + GAP, area.y + text_down, Fit(canvas, text, area.width - GAP), on ? ACCENT : WHITE);
			spots.push_back({ area, click, help });
		};
		const Area cross{ top.x + top.width - 30, top.y, 30, top.height };
		canvas.CloseIcon(cross, pointing && cross.Has(mouse_x, mouse_y) ? WHITE : GRAY);
		spots.push_back({ cross, [this] { Close(); }, "Closes the menu. Esc and the key that opened it do that too." });

		// Tabs and the search.
		int x = panel.x + GAP;
		int y = panel.y + top.height + GAP;
		const auto tabs = host.Tabs();
		for (int i = 0; i < static_cast<int>(tabs.size()); ++i) {
			const Area area{ x, y, canvas.TextWidth(tabs[i]) + 4 * GAP, row_height - 1 };
			const bool chosen = !searching && i == tab;
			if (chosen) {
				canvas.Fill(area, TAB);
				canvas.Fill({ area.x, area.y + area.height - 2, area.width, 2 }, ACCENT);
			} else if (pointing && choices.empty() && area.Has(mouse_x, mouse_y)) {
				canvas.Fill(area, CONTROL);
			}
			canvas.Text(area.x + 2 * GAP, y + text_down, tabs[i], chosen ? ACCENT : WHITE);
			spots.push_back({ area, [this, i] { ShowTab(i); }, "" });
			x += area.width;
		}
		const int right = panel.x + panel.width - GAP, field = std::min(right - x - GAP, 200);
		if (field > 60) {
			const Area area{ right - field, y, field, row_height - 1 };
			canvas.Fill(area, { BACKGROUND.r * 0.7f, BACKGROUND.g * 0.7f, BACKGROUND.b * 0.7f, 1 }, 4);
			canvas.Border(area, searching ? ACCENT : pointing && area.Has(mouse_x, mouse_y) ? GRAY : BORDER, 4);
			const auto key = KeyText(Action::SEARCH);
			canvas.Text(area.x + 7, y + text_down, Fit(canvas, searching ? query + "_" : "Search" + (key.empty() ? "" : " (" + key + ")"), field - 14), searching ? WHITE : GRAY);
			spots.push_back({ area, [this] { Do(Action::SEARCH); }, ActionHelp(Action::SEARCH) });
		}

		// The columns.
		y += row_height + GAP;
		const bool with_buttons = !searching && tab == 0;
		const int region = panel.height - (other_height - buttons_height), count = static_cast<int>(lists.size());
		const int footer = panel.y + panel.height - FooterHeight(canvas);
		const int inside = panel.width - 2 * GAP;
		const int left = count > 1 ? static_cast<int>(inside * LEFT_SHARE) : inside;
		const Area columns[] = { { panel.x + GAP, y, left, region }, { panel.x + GAP + left + 11, y, inside - left - 11, region } };
		for (int i = 0; i < count && i < 2; ++i) {
			const int height = region - (with_buttons ? buttons_height : 0);
			lists[i].area = { columns[i].x, y, columns[i].width, height };
			lists[i].count = height / row_height;
			lists[i].Scroll(lists[i].first);
			DrawList(canvas, i);
		}
		if (count > 1)
			canvas.Fill({ panel.x + GAP + left + 5, y - GAP / 2, 1, footer - y + GAP / 2 }, DIVIDER);

		// The buttons, at the bottom of their column.
		if (with_buttons) {
			// From and to are parts of the width of the column.
			const auto place = [&](int column, int row, float from, float to, Action action, bool important = false) {
				const auto& in = columns[column];
				const int whole = in.width + BUTTON_GAP, start = static_cast<int>(whole * from), end = static_cast<int>(whole * to);
				const Area area{ in.x + start, footer - GAP - buttons_height + row * (row_height + BUTTON_GAP) + BUTTON_GAP, end - start - BUTTON_GAP, row_height };
				DrawButton(canvas, area, action, important);
			};
			place(0, 0, 0, 1, Action::PICK, true);
			place(0, 1, 0, 0.5f, Action::TRACK_ALL);
			place(0, 1, 0.5f, 1, Action::HIDE);
			const int side = count > 1 ? 1 : 0;
			place(side, 0, 0, 0.33f, Action::TRACK);
			place(side, 0, 0.33f, 0.67f, Action::TRACK_TYPE);
			place(side, 0, 0.67f, 1, Action::RENAME);
			// The one with a key needs more room.
			place(side, 1, 0, 0.45f, Action::STOP_ALL);
			place(side, 1, 0.45f, 1, Action::KEEP_POINTER);
		}

		// Help.
		auto text = Hint();
		const Color* color = &GRAY;
		if (!message.empty() && host.Time() - message_time < MESSAGE_SECONDS && !Typing()) {
			text = message;
			color = &ACCENT;
		} else if (text.empty() && !pointing && HasPointerKey()) {
			text = host.KeepsPointer() ? "Press " + KeyOf(Action::POINTER) + " to use the mouse and the keys of the menu again."
				: "Hold " + KeyOf(Action::POINTER) + " to use the mouse and the keys of the menu. \"" + ActionName(Action::KEEP_POINTER) + "\" is a button for that.";
		} else if (text.empty()) {
			text = "Click a setting for its next value, and right click it for the one before. Click a monster in the level to track it, and right click it to stop that.";
		}
		canvas.Fill({ panel.x, footer, panel.width, 1 }, DIVIDER);
		DrawWrapped(canvas, panel.x + 10, footer + 4, panel.width - 20 - CORNER, text, *color);
		canvas.Border(panel, BORDER, ROUND);

		// Dots show where to pull to change the size. The right and the bottom edge can be pulled too.
		const int right_edge = panel.x + panel.width, bottom_edge = panel.y + panel.height;
		const bool on_corner = drag == Drag::SIZE ? drag_edges == (RIGHT | BOTTOM) : drag == Drag::NONE && choices.empty() && EdgesAtPointer() == (RIGHT | BOTTOM);
		constexpr int DOTS[][2] = { { 7, 7 }, { 11, 7 }, { 7, 11 }, { 15, 7 }, { 11, 11 }, { 7, 15 } };
		for (const auto& dot : DOTS)
			canvas.Fill({ right_edge - dot[0], bottom_edge - dot[1], 2, 2 }, on_corner ? ACCENT : GRAY);
		DrawChoices(canvas);
	}
}
