#include "menu.hpp"

#include <algorithm>

#include <hlsdk.hpp>
#include "HLSDK/public/keydefs.h"

#include "presets.hpp"

namespace presets
{
	namespace
	{
		const Color BACKGROUND{ 0.05f, 0.05f, 0.06f, 0.92f };
		const Color DARK{ 0, 0, 0, 0.45f };
		const Color BUTTON{ 1, 1, 1, 0.08f };
		const Color HOVER{ 1, 0.63f, 0, 0.35f };
		const Color SELECTED{ 1, 0.63f, 0, 0.22f };
		const Color ACCENT{ 1, 0.69f, 0.1f };
		const Color WHITE{ 0.95f, 0.95f, 0.95f };
		const Color GRAY{ 0.62f, 0.62f, 0.62f };
		const Color DISABLED{ 0.36f, 0.36f, 0.36f };
		const Color RED{ 1, 0.4f, 0.35f };

		constexpr int GAP = 8;

		const char* const PART_NAMES[PART_COUNT] = { "BXT settings", "Plugin settings", "Which plugins are loaded", "Key binds" };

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
			if (canvas.TextWidth(text) <= width) {
				canvas.Text(x, y, text, color);
				return;
			}
			auto end = text.rfind(' ');
			while (end != std::string::npos && end > 0 && canvas.TextWidth(text.substr(0, end)) > width)
				end = text.rfind(' ', end - 1);
			if (end == std::string::npos || end == 0) {
				canvas.Text(x, y, Fit(canvas, text, width), color);
				return;
			}
			canvas.Text(x, y, text.substr(0, end), color);
			canvas.Text(x, y + canvas.line, Fit(canvas, text.substr(end + 1), width), color);
		}
	}

	bool Area::Has(float px, float py) const
	{
		return px >= x && px < x + width && py >= y && py < y + height;
	}

	Menu::Menu(Actions& actions)
		: actions(actions)
	{
	}

	void Menu::Open()
	{
		open = true;
		mode = Mode::LIST;
		message = { true, "" };
		mouse_x = mouse_y = -1;
		Refresh();
	}

	void Menu::Close()
	{
		open = false;
	}

	void Menu::Refresh()
	{
		const auto name = Selected() ? *Selected() : std::string();
		names = actions.Names();
		selected = std::min(selected, std::max(static_cast<int>(names.size()) - 1, 0));
		Select(name);
	}

	const std::string* Menu::Selected() const
	{
		return selected < static_cast<int>(names.size()) ? &names[selected] : nullptr;
	}

	void Menu::Select(const std::string& name)
	{
		for (size_t i = 0; i < names.size(); ++i)
			if (SameName(names[i], name))
				selected = static_cast<int>(i);
		Move(0);
	}

	void Menu::Move(int by)
	{
		const int last = std::max(static_cast<int>(names.size()) - 1, 0);
		selected = std::min(std::max(selected + by, 0), last);
		first = std::min(std::max(first, selected - rows + 1), selected);
		description = Selected() ? actions.Describe(*Selected()) : "";
	}

	bool Menu::Enabled(Action action)
	{
		switch (action) {
		case Action::LOAD:
		case Action::UPDATE:
		case Action::RENAME:
		case Action::REMOVE:
			return Selected() != nullptr;
		case Action::UNDO:
			return actions.CanUndo();
		default:
			return true;
		}
	}

	void Menu::Tell(const Actions::Result& result)
	{
		message = result;
		Refresh();
	}

	void Menu::Run(Action action)
	{
		if (!Enabled(action))
			return;
		message = { true, "" };
		switch (action) {
		case Action::LOAD:
			Tell(actions.Load(*Selected()));
			break;
		case Action::UNDO:
			Tell(actions.Undo());
			break;
		case Action::RESTORE:
			actions.SetRestores(!actions.Restores());
			break;
		case Action::NEW:
			mode = Mode::NEW;
			typed.clear();
			parts = ALL_PARTS;
			break;
		case Action::RENAME:
			mode = Mode::RENAME;
			typed = *Selected();
			break;
		case Action::UPDATE:
			mode = Mode::UPDATE;
			parts = actions.Parts(*Selected());
			break;
		case Action::REMOVE:
			mode = Mode::REMOVE;
			break;
		case Action::CLOSE:
			Close();
			break;
		case Action::OK:
			Confirm();
			break;
		case Action::CANCEL:
			mode = Mode::LIST;
			break;
		case Action::NONE:
		case Action::PART:
			break;
		}
	}

	void Menu::Confirm()
	{
		if (Typing()) {
			while (!typed.empty() && typed.back() == ' ')
				typed.pop_back();
			if (!Files::ValidName(typed)) {
				message = { false, typed.empty() ? "Type a name first." : "This name can't be used." };
				return;
			}
			const bool same = mode == Mode::RENAME && SameName(typed, *Selected());
			const bool taken = std::any_of(names.begin(), names.end(), [&](const auto& name) { return SameName(name, typed); });
			if (taken && !same) {
				message = { false, "There's already a preset with this name." };
				return;
			}
		}

		if (Saving() && !parts) {
			message = { false, "Choose what the preset includes first." };
			return;
		}

		Actions::Result result{ true, "" };
		if (mode == Mode::NEW)
			result = actions.Save(typed, parts);
		else if (mode == Mode::RENAME)
			result = actions.Rename(*Selected(), typed);
		else if (mode == Mode::UPDATE)
			result = actions.Save(*Selected(), parts);
		else if (mode == Mode::REMOVE)
			result = actions.Delete(*Selected());
		const bool select = Typing() && result.ok;
		mode = Mode::LIST;
		Tell(result);
		if (select)
			Select(typed);
	}

	void Menu::KeyDown(int key, bool shift)
	{
		if (key == K_MOUSE1) {
			Click();
			return;
		}

		if (mode != Mode::LIST) {
			if (key == K_ESCAPE) {
				Run(Action::CANCEL);
			} else if (key == K_ENTER || key == K_KP_ENTER) {
				Run(Action::OK);
			} else if (Saving() && key >= K_F1 && key < K_F1 + PART_COUNT) {
				parts ^= 1u << (key - K_F1);
			} else if (Typing()) {
				if (key == K_BACKSPACE && !typed.empty())
					typed.pop_back();
				if (key < ' ' || key >= K_BACKSPACE)
					return;
				auto letter = static_cast<char>(key);
				if (shift && letter >= 'a' && letter <= 'z')
					letter = static_cast<char>(letter - 'a' + 'A');
				else if (shift && letter == '-')
					letter = '_';
				if (Files::ValidLetter(letter) && typed.size() < Files::MAX_NAME && (letter != ' ' || !typed.empty()))
					typed += letter;
			}
			return;
		}

		switch (key) {
		case K_ESCAPE: Run(Action::CLOSE); break;
		case K_UPARROW: case K_KP_UPARROW: case K_MWHEELUP: Move(-1); break;
		case K_DOWNARROW: case K_KP_DOWNARROW: case K_MWHEELDOWN: Move(1); break;
		case K_PGUP: case K_KP_PGUP: Move(-rows); break;
		case K_PGDN: case K_KP_PGDN: Move(rows); break;
		case K_HOME: case K_KP_HOME: Move(-static_cast<int>(names.size())); break;
		case K_END: case K_KP_END: Move(static_cast<int>(names.size())); break;
		case K_ENTER: case K_KP_ENTER: Run(Action::LOAD); break;
		case K_DEL: case K_KP_DEL: Run(Action::REMOVE); break;
		case 'n': Run(Action::NEW); break;
		case 'u': Run(Action::UPDATE); break;
		case 'r': Run(Action::RENAME); break;
		case 'z': Run(Action::UNDO); break;
		case 's': Run(Action::RESTORE); break;
		default: break;
		}
	}

	void Menu::MoveMouse(float x, float y)
	{
		if (mouse_x < 0 || (x == 0 && y == 0))
			return;
		mouse_x = std::min(std::max(mouse_x + x, 0.0f), static_cast<float>(screen_width - 1));
		mouse_y = std::min(std::max(mouse_y + y, 0.0f), static_cast<float>(screen_height - 1));
	}

	void Menu::Click()
	{
		for (const auto& button : buttons) {
			if (button.area.Has(mouse_x, mouse_y)) {
				if (button.action == Action::PART)
					parts ^= 1u << button.part;
				else
					Run(button.action);
				return;
			}
		}
		if (mode != Mode::LIST || !list.Has(mouse_x, mouse_y))
			return;
		const int row = first + (static_cast<int>(mouse_y) - list.y) / row_height;
		if (row < static_cast<int>(names.size())) {
			message = { true, "" };
			Move(row - selected);
		}
	}

	void Menu::DrawButton(Canvas& canvas, const Area& area, Action action, const std::string& text, const std::string& key)
	{
		const bool enabled = Enabled(action);
		canvas.Fill(area, enabled && area.Has(mouse_x, mouse_y) ? HOVER : BUTTON);
		const int y = area.y + (area.height - canvas.line) / 2;
		canvas.Text(area.x + GAP, y, text, enabled ? WHITE : DISABLED);
		canvas.Text(area.x + area.width - GAP - canvas.TextWidth(key), y, key, enabled ? GRAY : DISABLED);
		buttons.push_back({ action, area, 0 });
	}

	void Menu::DrawParts(Canvas& canvas)
	{
		canvas.Text(list.x + GAP, list.y + 4, "The preset includes:", GRAY);
		for (int part = 0; part < PART_COUNT; ++part) {
			const Area row{ list.x, list.y + (part + 1) * row_height, list.width, row_height };
			const bool on = parts & (1u << part);
			if (row.Has(mouse_x, mouse_y))
				canvas.Fill(row, HOVER);
			const int size = canvas.line - 2;
			const Area box{ row.x + GAP, row.y + (row_height - size) / 2, size, size };
			canvas.Fill(box, { 1, 1, 1, 0.2f });
			if (on)
				canvas.Fill({ box.x + 3, box.y + 3, size - 6, size - 6 }, ACCENT);
			const auto key = "F" + std::to_string(part + 1);
			const int key_x = row.x + row.width - GAP - canvas.TextWidth(key);
			const int text_x = box.x + size + GAP;
			canvas.Text(text_x, row.y + 4, Fit(canvas, PART_NAMES[part], key_x - GAP - text_x), on ? WHITE : GRAY);
			canvas.Text(key_x, row.y + 4, key, GRAY);
			buttons.push_back({ Action::PART, row, part });
		}
	}

	void Menu::DrawNames(Canvas& canvas)
	{
		if (names.empty())
			DrawWrapped(canvas, list.x + GAP, list.y + 4, list.width - 2 * GAP, "No presets yet. Press N to save your current settings as one.", GRAY);
		for (int i = first; i < static_cast<int>(names.size()) && i < first + rows; ++i) {
			const Area row{ list.x, list.y + (i - first) * row_height, list.width, row_height };
			if (i == selected)
				canvas.Fill(row, SELECTED);
			else if (mode == Mode::LIST && row.Has(mouse_x, mouse_y))
				canvas.Fill(row, BUTTON);
			const std::string mark = actions.LoadedLast(names[i]) ? "loaded" : "";
			const int mark_x = row.x + row.width - 2 * GAP - canvas.TextWidth(mark);
			canvas.Text(mark_x, row.y + 4, mark, GRAY);
			canvas.Text(row.x + GAP, row.y + 4, Fit(canvas, names[i], mark_x - row.x - 2 * GAP), i == selected ? ACCENT : WHITE);
		}
		const int count = static_cast<int>(names.size());
		if (count > rows) {
			const int bar = std::max(list.height * rows / count, 8);
			canvas.Fill({ list.x + list.width - 4, list.y + (list.height - bar) * first / (count - rows), 4, bar }, GRAY);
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

	void Menu::Draw(Canvas& canvas)
	{
		if (!open)
			return;
		screen_width = canvas.width;
		screen_height = canvas.height;
		if (mouse_x < 0) {
			mouse_x = canvas.width / 2.0f;
			mouse_y = canvas.height / 2.0f;
		}
		buttons.clear();

		const int line = canvas.line;
		row_height = line + 8;
		// The widest button text with its key, in any font.
		const int side = std::max(canvas.TextWidth("Save current as new") + canvas.TextWidth("Enter") + 4 * GAP, 150);
		const int width = std::min(std::max(canvas.width / 2, side * 5 / 2), canvas.width - 2 * GAP);
		const int footer = 4 * line + 3 * GAP;
		const int header = line + 2 * GAP;
		const int height = std::min(std::max(canvas.height * 3 / 5, header + footer + 9 * (row_height + 4)), canvas.height - 2 * GAP);
		const Area panel{ (canvas.width - width) / 2, (canvas.height - height) / 2, width, height };
		const int left = panel.x + GAP, inside = width - 2 * GAP;

		canvas.Fill(panel, BACKGROUND);
		canvas.Fill({ panel.x, panel.y, panel.width, 2 }, ACCENT);
		canvas.Text(left, panel.y + GAP, "BXT presets", ACCENT);

		list = { left, panel.y + header, inside - side - GAP, height - header - footer };
		rows = std::max(list.height / row_height, 1);
		first = std::min(std::max(first, selected - rows + 1), selected);
		canvas.Fill(list, DARK);
		if (Saving())
			DrawParts(canvas);
		else
			DrawNames(canvas);

		const int side_x = left + inside - side;
		int y = list.y;
		const auto button = [&](Action action, const char* text, const char* key) {
			DrawButton(canvas, { side_x, y, side, row_height }, action, text, key);
			y += row_height + 4;
		};

		const int bottom = list.y + list.height + GAP;
		if (mode == Mode::LIST) {
			button(Action::LOAD, "Load", "Enter");
			button(Action::NEW, "Save current as new", "N");
			button(Action::UPDATE, "Update with current", "U");
			button(Action::RENAME, "Rename", "R");
			button(Action::REMOVE, "Delete", "Del");
			button(Action::UNDO, "Undo last load", "Z");
			button(Action::RESTORE, actions.Restores() ? "Load at start: on" : "Load at start: off", "S");
			button(Action::CLOSE, "Close", "Esc");
			DrawWrapped(canvas, left, bottom, inside, description, GRAY);
		} else {
			button(Action::OK, Typing() ? "Save" : mode == Mode::UPDATE ? "Update" : "Delete", "Enter");
			button(Action::CANCEL, "Cancel", "Esc");
			if (Typing()) {
				canvas.Text(left, bottom, mode == Mode::NEW ? "Name of the new preset:" : "New name:", WHITE);
				const Area field{ left, bottom + line, inside, line + 4 };
				canvas.Fill(field, BUTTON);
				canvas.Text(field.x + 4, field.y + 2, typed + "_", ACCENT);
			} else {
				DrawWrapped(canvas, left, bottom, inside, mode == Mode::UPDATE
					? "Replace everything in \"" + *Selected() + "\" with what you have now?"
					: "Delete \"" + *Selected() + "\"? This can't be undone.", WHITE);
			}
		}
		DrawWrapped(canvas, left, bottom + 2 * line + GAP, inside, message.text, message.ok ? WHITE : RED);
		DrawPointer(canvas);
	}
}
