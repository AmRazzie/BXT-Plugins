#include "menu.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <iomanip>
#include <locale>
#include <sstream>
#include <utility>

#include <hlsdk.hpp>
#include "HLSDK/public/keydefs.h"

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
		constexpr int COLUMNS = 4, BUTTON_ROWS = 5;
		constexpr int MOST_ROWS = 12;

		struct ActionInfo
		{
			MenuAction action;
			const char* text;
			const char* name; // In the variable with the keys.
			int key;
		};

		const ActionInfo ACTIONS[COLUMNS * BUTTON_ROWS] = {
			{ MenuAction::ADD, "New camera", "add", 'n' },
			{ MenuAction::PLACE, "Move it here", "place", 'p' },
			{ MenuAction::CONTROL, "Fly it", "fly", 'f' },
			{ MenuAction::SWITCH, "Switch view", "view", 'c' },
			{ MenuAction::RENAME, "Rename", "rename", 'r' },
			{ MenuAction::REMOVE, "Remove", "remove", K_DEL },
			{ MenuAction::LOCK, "Lock camera", "lock", 'k' },
			{ MenuAction::PICTURE, "Hide picture", "picture", 'h' },
			{ MenuAction::SAVE_ALL, "Save all", "save", 's' },
			{ MenuAction::LOAD_ALL, "Load all", "load", 'l' },
			{ MenuAction::DEFAULTS, "Use defaults", "defaults", 'd' },
			{ MenuAction::MAKE_DEFAULT, "Make default", "make_default", 'm' },
			{ MenuAction::RECORD, "Record video", "record", 'v' },
			{ MenuAction::RECORD_DEMO, "Record demo", "record_demo", 'b' },
			{ MenuAction::DEMOS, "Demos", "demos", 't' },
			{ MenuAction::PAGE, "Options", "options", 'o' },
			{ MenuAction::DEMO_BACK, "Demo back", "demo_back", ',' },
			{ MenuAction::DEMO_PAUSE, "Pause demo", "demo_pause", K_SPACE },
			{ MenuAction::DEMO_FORWARD, "Demo forward", "demo_forward", '.' },
			{ MenuAction::CLOSE, "Close", "close", K_ESCAPE },
		};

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

		void DrawScrollBar(Canvas& canvas, const Area& area, int count, int first, int rows)
		{
			if (count <= rows)
				return;
			const int bar = std::max(area.height * rows / count, 8);
			canvas.Fill({ area.x + area.width - 4, area.y + (area.height - bar) * first / (count - rows), 4, bar }, GRAY);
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

	void Menu::Open()
	{
		open = true;
		typing = false;
		changed_key = -1;
		moving = false;
		page = MenuPage::CAMERA;
		dragged = -1;
		message.clear();
		mouse_x = mouse_y = -1;
		buttons.clear();
		rows.clear();
		setting = first_setting = 0;
		Refresh();
	}

	void Menu::Close()
	{
		open = false;
		typing = false;
		changed_key = -1;
		dragged = -1;
		moving = false;
	}

	void Menu::ReadKeys()
	{
		static_assert(sizeof(ACTIONS) / sizeof(ACTIONS[0]) == ACTION_COUNT, "Every action needs a key");
		for (int i = 0; i < ACTION_COUNT; ++i)
			keys[i] = ACTIONS[i].key;
		std::istringstream stream(actions.Keys());
		for (std::string word; stream >> word;) {
			const auto split = word.find('=');
			if (split == std::string::npos)
				continue;
			const auto name = word.substr(0, split), key_name = word.substr(split + 1);
			for (int i = 0; i < ACTION_COUNT; ++i)
				for (int key = 1; key < 256 && ACTIONS[i].name == name; ++key)
					if (KeyName(key) == key_name && !IsFixed(key))
						keys[i] = key;
		}
	}

	// Gives the action of the row another key. If another action has that key, it gets the old one.
	void Menu::ChangeKey(int key)
	{
		const int row = changed_key;
		const auto name = KeyName(key);
		if (key == K_ESCAPE) {
			changed_key = -1;
			message.clear();
			return;
		}
		if (name.empty() || IsFixed(key)) {
			message = name.empty() ? "This key can't be used." : name + " always does the same in the menu. Press another key.";
			return;
		}
		changed_key = -1;
		const auto same = std::find(keys, keys + ACTION_COUNT, key);
		const bool opens = row >= static_cast<int>(settings.size()) - 1;
		if (!opens && settings.back().text == name) {
			message = name + " already opens and closes the menu.";
			return;
		}
		if (opens) {
			if (same != keys + ACTION_COUNT) {
				message = name + " is already used in the menu.";
				return;
			}
			actions.SetOpenKey(name);
			message = name + " opens and closes the menu now. What it did before is replaced.";
			return;
		}
		if (same != keys + ACTION_COUNT)
			*same = keys[row];
		keys[row] = key;
		std::string text;
		for (int i = 0; i < ACTION_COUNT; ++i)
			if (keys[i] != ACTIONS[i].key)
				text += (text.empty() ? "" : " ") + std::string(ACTIONS[i].name) + "=" + KeyName(keys[i]);
		actions.SetKeys(text);
		message = "\"" + std::string(ACTIONS[row].text) + "\" is on " + name + " now.";
		Refresh();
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
			const auto add = [&](const std::string& name, const std::string& key) {
				Setting row;
				row.name = name;
				row.text = static_cast<int>(settings.size()) == changed_key ? "Press a key" : key.empty() ? "None" : key;
				row.slider = false;
				settings.push_back(row);
			};
			// Esc always closes it.
			for (int i = 0; i < ACTION_COUNT - 1; ++i)
				add(ACTIONS[i].text, KeyName(keys[i]));
			auto open_key = actions.OpenKey();
			for (auto& letter : open_key)
				letter = static_cast<char>(std::toupper(static_cast<unsigned char>(letter)));
			add("Open this menu", open_key);
		} else {
			settings = actions.Settings(page);
		}
		setting = Clamp(setting, 0, static_cast<int>(settings.size()) - 1);
		if (cameras.empty())
			typing = false;
	}

	bool Menu::Enabled(MenuAction action)
	{
		switch (action) {
		case MenuAction::DEFAULTS:
			return !cameras.empty() || page == MenuPage::KEYS;
		case MenuAction::ADD:
		case MenuAction::PLACE:
		case MenuAction::LOAD_ALL:
		case MenuAction::PICTURE:
		case MenuAction::DEMOS:
		case MenuAction::PAGE:
		case MenuAction::CLOSE:
			return true;
		case MenuAction::RECORD_DEMO:
			return actions.Demo() == MenuDemo::NONE;
		case MenuAction::DEMO_BACK:
		case MenuAction::DEMO_PAUSE:
		case MenuAction::DEMO_FORWARD:
			return actions.Demo() != MenuDemo::NONE;
		case MenuAction::RECORD:
			return !cameras.empty() || actions.Recording();
		default:
			return !cameras.empty();
		}
	}

	void Menu::Run(MenuAction action)
	{
		if (!Enabled(action))
			return;
		message.clear();
		if (action == MenuAction::CLOSE) {
			Close();
		} else if (action == MenuAction::PAGE || action == MenuAction::DEMOS) {
			if (action == MenuAction::DEMOS)
				page = page == MenuPage::DEMOS ? MenuPage::CAMERA : MenuPage::DEMOS;
			else
				page = page == MenuPage::OPTIONS ? MenuPage::KEYS : page == MenuPage::KEYS ? MenuPage::CAMERA : MenuPage::OPTIONS;
			setting = first_setting = 0;
			dragged = -1;
			Refresh();
		} else if (action == MenuAction::DEFAULTS && page == MenuPage::KEYS) {
			actions.SetKeys("");
			message = "The buttons have their normal keys again.";
			Refresh();
		} else if (action == MenuAction::RENAME) {
			typing = true;
			typed = cameras[camera];
		} else {
			message = actions.Run(action);
			Refresh();
		}
	}

	void Menu::Confirm()
	{
		while (!typed.empty() && typed.back() == ' ')
			typed.pop_back();
		message = typed.empty() ? "Type a name first." : actions.Rename(typed);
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
	}

	void Menu::Step(int index, int direction)
	{
		if (index < 0 || index >= static_cast<int>(settings.size()))
			return;
		if (page == MenuPage::KEYS) {
			changed_key = index;
			message = "Press the new key, or Esc to keep the old one.";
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
		message = actions.Set(page, index, value);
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
		message = actions.Set(page, dragged, value);
		Refresh();
	}

	void Menu::MovePanel()
	{
		const auto part = [](float place, int room) { return room > 0 ? std::min(std::max(place / room, 0.0f), 1.0f) : 0; };
		panel_x = part(mouse_x - hold_x, screen_width - panel.width);
		panel_y = part(mouse_y - hold_y, screen_height - panel.height);
		moved = true;
	}

	void Menu::Click()
	{
		if (title.Has(mouse_x, mouse_y)) {
			moving = true;
			hold_x = mouse_x - panel.x;
			hold_y = mouse_y - panel.y;
			return;
		}
		for (const auto& button : buttons) {
			if (button.area.Has(mouse_x, mouse_y)) {
				Run(button.action);
				return;
			}
		}
		if (camera_area.Has(mouse_x, mouse_y)) {
			const int row = first_camera + (static_cast<int>(mouse_y) - camera_area.y) / row_height;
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
		if (camera_area.Has(mouse_x, mouse_y)) {
			SelectCamera(camera - direction);
			return;
		}
		// Nothing should happen there only because of scrolling.
		if (page == MenuPage::KEYS || page == MenuPage::DEMOS) {
			if (setting_area.Has(mouse_x, mouse_y))
				SelectSetting(setting - direction);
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

		switch (key) {
		case K_MOUSE1: Click(); return;
		case K_MWHEELUP: Wheel(1); return;
		case K_MWHEELDOWN: Wheel(-1); return;
		case K_UPARROW: case K_KP_UPARROW: SelectSetting(setting - 1); return;
		case K_DOWNARROW: case K_KP_DOWNARROW: SelectSetting(setting + 1); return;
		case K_LEFTARROW: case K_KP_LEFTARROW: Step(setting, -1); return;
		case K_RIGHTARROW: case K_KP_RIGHTARROW: case K_ENTER: Step(setting, 1); return;
		case K_PGUP: case K_KP_PGUP: SelectCamera(camera - 1); return;
		case K_PGDN: case K_KP_PGDN: SelectCamera(camera + 1); return;
		default: break;
		}
		const auto found = std::find(keys, keys + ACTION_COUNT, key);
		if (found != keys + ACTION_COUNT)
			Run(ACTIONS[found - keys].action);
	}

	void Menu::KeyUp(int key)
	{
		if (key != K_MOUSE1)
			return;
		dragged = -1;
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
		mouse_x = std::min(std::max(mouse_x + x, 0.0f), static_cast<float>(screen_width - 1));
		mouse_y = std::min(std::max(mouse_y + y, 0.0f), static_cast<float>(screen_height - 1));
		if (dragged >= 0)
			Drag();
		if (moving)
			MovePanel();
	}

	void Menu::DrawCameras(Canvas& canvas)
	{
		canvas.Fill(camera_area, DARK);
		const int count = static_cast<int>(cameras.size());
		first_camera = Clamp(first_camera, camera - visible_rows + 1, camera);
		first_camera = Clamp(first_camera, 0, std::max(count - visible_rows, 0));
		for (int i = first_camera; i < count && i < first_camera + visible_rows; ++i) {
			const Area row{ camera_area.x, camera_area.y + (i - first_camera) * row_height, camera_area.width, row_height };
			if (i == camera)
				canvas.Fill(row, SELECTED);
			else if (row.Has(mouse_x, mouse_y))
				canvas.Fill(row, BUTTON);
			canvas.Text(row.x + GAP, row.y + 4, Fit(canvas, cameras[i], row.width - 3 * GAP), i == camera ? ACCENT : WHITE);
		}
		DrawScrollBar(canvas, camera_area, count, first_camera, visible_rows);
	}

	void Menu::DrawSettings(Canvas& canvas)
	{
		canvas.Fill(setting_area, DARK);
		rows.clear();
		const int count = static_cast<int>(settings.size());
		if (count == 0) {
			DrawWrapped(canvas, setting_area.x + GAP, setting_area.y + 4, setting_area.width - 2 * GAP,
				page == MenuPage::DEMOS ? "There are no demos in the folder of the game. \"Record demo\" makes one."
				: "There's no camera on this map yet. \"New camera\" adds one where you are.", GRAY);
			return;
		}
		first_setting = Clamp(first_setting, setting - visible_rows + 1, setting);
		first_setting = Clamp(first_setting, 0, std::max(count - visible_rows, 0));
		// Demos can have long names.
		const int name_width = setting_area.width * (page == MenuPage::DEMOS ? 3 : 2) / 5;
		const int value_width = canvas.TextWidth("0000.00") + GAP;
		for (int i = first_setting; i < count && i < first_setting + visible_rows; ++i) {
			const auto& shown = settings[i];
			const Area area{ setting_area.x, setting_area.y + (i - first_setting) * row_height, setting_area.width, row_height };
			const bool hover = dragged < 0 ? area.Has(mouse_x, mouse_y) : i == dragged;
			if (i == setting)
				canvas.Fill(area, BUTTON);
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
		DrawScrollBar(canvas, setting_area, count, first_setting, visible_rows);
	}

	void Menu::DrawButtons(Canvas& canvas, Area area)
	{
		buttons.clear();
		const int width = (area.width - (COLUMNS - 1) * 4) / COLUMNS;
		for (int i = 0; i < COLUMNS * BUTTON_ROWS; ++i) {
			const auto& info = ACTIONS[i];
			const Area place{ area.x + i % COLUMNS * (width + 4), area.y + i / COLUMNS * (row_height + 4), width, row_height };
			std::string text = info.text;
			if (info.action == MenuAction::RECORD && actions.Recording())
				text = "Stop video";
			if (info.action == MenuAction::RECORD_DEMO && actions.RecordingDemo())
				text = "Stop demo";
			if (info.action == MenuAction::LOCK && actions.Locked())
				text = "Unlock camera";
			if (info.action == MenuAction::PICTURE && !actions.ShowsPicture())
				text = "Show picture";
			if (info.action == MenuAction::PAGE && page != MenuPage::CAMERA)
				text = page == MenuPage::OPTIONS ? "Keys" : page == MenuPage::KEYS ? "Camera" : text;
			if (info.action == MenuAction::DEMOS && page == MenuPage::DEMOS)
				text = "Camera";
			if (info.action == MenuAction::DEMO_PAUSE && actions.Demo() == MenuDemo::PAUSED)
				text = "Resume demo";
			const auto key = info.action == MenuAction::CLOSE ? "ESC" : KeyName(keys[i]);
			const bool enabled = Enabled(info.action) && !Typing();
			canvas.Fill(place, enabled && place.Has(mouse_x, mouse_y) && dragged < 0 ? HOVER : BUTTON);
			const int y = place.y + (place.height - canvas.line) / 2;
			canvas.Text(place.x + GAP, y, Fit(canvas, text, place.width - 3 * GAP - canvas.TextWidth(key)), enabled ? WHITE : DISABLED);
			canvas.Text(place.x + place.width - GAP - canvas.TextWidth(key), y, key, enabled ? GRAY : DISABLED);
			buttons.push_back({ info.action, place });
		}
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
		Refresh();
		screen_width = canvas.width;
		screen_height = canvas.height;

		const int line = canvas.line;
		row_height = line + 8;
		// The widest button text with its key, in any font.
		const int button = canvas.TextWidth("Unlock camera ") + canvas.TextWidth("DEL") + 3 * GAP;
		const int width = std::min(std::max(canvas.width / 2, COLUMNS * (button + 4) + 2 * GAP), canvas.width - 2 * GAP);
		const int header = line + 2 * GAP;
		const int button_height = BUTTON_ROWS * (row_height + 4);
		const int footer = GAP + button_height + GAP + 2 * line + GAP;
		visible_rows = Clamp((canvas.height - 2 * GAP - header - footer) / row_height, 1, MOST_ROWS);
		const int height = header + visible_rows * row_height + footer;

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
		const int list_width = inside * 3 / 10;
		camera_area = { left, panel.y + header, list_width, visible_rows * row_height };
		setting_area = { left + list_width + GAP, camera_area.y, inside - list_width - GAP, camera_area.height };
		canvas.Text(left, panel.y + GAP, "BXT cameras", ACCENT);
		canvas.Text(setting_area.x, panel.y + GAP, Fit(canvas, page == MenuPage::DEMOS ? "Demos in the folder of the game"
			: page == MenuPage::KEYS ? "Keys of the menu"
			: page == MenuPage::OPTIONS ? "Options for all cameras"
			: cameras.empty() ? "" : "Settings of \"" + cameras[camera] + "\"", setting_area.width), GRAY);
		DrawCameras(canvas);
		DrawSettings(canvas);
		DrawButtons(canvas, { left, camera_area.y + camera_area.height + GAP, inside, button_height });

		const int bottom = camera_area.y + camera_area.height + GAP + button_height + GAP;
		if (typing) {
			const std::string label = "New name: ";
			canvas.Text(left, bottom, label, WHITE);
			canvas.Text(left + canvas.TextWidth(label), bottom, typed + "_", ACCENT);
			canvas.Text(left, bottom + line, message.empty() ? "Enter renames it, and Esc cancels." : message, GRAY);
		} else {
			DrawWrapped(canvas, left, bottom, inside, message, WHITE);
		}
		DrawPointer(canvas);
	}
}
