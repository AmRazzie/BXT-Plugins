#include "menu.hpp"

#include <algorithm>
#include <cmath>

#include <hlsdk.hpp>
#include "HLSDK/public/keydefs.h"

#include "presets.hpp"

namespace presets
{
	namespace
	{
		// The same as in the Plugins menu.
		const Color DARK{ 0x11 / 255.0f, 0x12 / 255.0f, 0x14 / 255.0f };
		const Color SWITCH_OFF{ 0x61 / 255.0f, 0x68 / 255.0f, 0x72 / 255.0f };
		constexpr float EDGE = 4, BAR = 5, PAD = 6, GAP = 4;

		const char* const PART_NAMES[PART_COUNT] = { "BXT settings", "Plugin settings", "Loaded plugins", "Key binds" };

		Color Mix(const Color& from, const Color& to, float part)
		{
			return { from.r + (to.r - from.r) * part, from.g + (to.g - from.g) * part, from.b + (to.b - from.b) * part, 1 };
		}

		Color Fade(Color color, float opacity)
		{
			color.a *= opacity;
			return color;
		}

		// What bigger text adds to the height of things.
		float Extra(const Look& look)
		{
			return std::max(std::round((look.text_size - 13) * 1.4f), 0.0f);
		}
	}

	bool Area::Has(float px, float py) const
	{
		return px >= x && px < x + width && py >= y && py < y + height;
	}

	void Menu::Scroll::By(int rows)
	{
		first = std::max(std::min(first + rows, count - visible), 0);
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
		pointer_x = pointer_y = -1;
		targets.clear();
		drag = nullptr;
		Refresh();
	}

	void Menu::Close()
	{
		open = false;
		drag = nullptr;
		targets.clear();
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
			if (SameName(names[i], name)) {
				if (selected != static_cast<int>(i))
					changes.first = 0;
				selected = static_cast<int>(i);
			}
		Move(0);
	}

	void Menu::Move(int by)
	{
		const int last = std::max(static_cast<int>(names.size()) - 1, 0);
		const int before = selected;
		selected = std::min(std::max(selected + by, 0), last);
		if (selected != before)
			changes.first = 0;
		show_selected = true;
		summary = Selected() ? actions.Describe(*Selected()) : Actions::Summary{};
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
		const bool select = (mode == Mode::NEW || mode == Mode::RENAME) && result.ok;
		mode = Mode::LIST;
		Tell(result);
		if (select)
			Select(typed);
	}

	bool Menu::KeyDown(int key, bool shift)
	{
		if (key == K_MOUSE1) {
			Click();
			return true;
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
				if (key >= ' ' && key < K_BACKSPACE) {
					auto letter = static_cast<char>(key);
					if (shift && letter >= 'a' && letter <= 'z')
						letter = static_cast<char>(letter - 'a' + 'A');
					else if (shift && letter == '-')
						letter = '_';
					if (Files::ValidLetter(letter) && typed.size() < Files::MAX_NAME && (letter != ' ' || !typed.empty()))
						typed += letter;
				}
			} else {
				return false;
			}
			return true;
		}

		if (key == K_MWHEELUP || key == K_MWHEELDOWN) {
			const int by = key == K_MWHEELUP ? -1 : 1;
			if (changes.area.Has(pointer_x, pointer_y))
				changes.By(3 * by);
			else
				Move(by);
			return true;
		}
		const auto letter = [&](Action action) {
			if (walking.count(key))
				return false;
			Run(action);
			return true;
		};
		switch (key) {
		case K_ESCAPE: Run(Action::CLOSE); return true;
		case K_UPARROW: case K_KP_UPARROW: Move(-1); return true;
		case K_DOWNARROW: case K_KP_DOWNARROW: Move(1); return true;
		case K_PGUP: case K_KP_PGUP: Move(-list.visible); return true;
		case K_PGDN: case K_KP_PGDN: Move(list.visible); return true;
		case K_HOME: case K_KP_HOME: Move(-static_cast<int>(names.size())); return true;
		case K_END: case K_KP_END: Move(static_cast<int>(names.size())); return true;
		case K_ENTER: case K_KP_ENTER: Run(Action::LOAD); return true;
		case K_DEL: case K_KP_DEL: Run(Action::REMOVE); return true;
		case 'n': return letter(Action::NEW);
		case 'u': return letter(Action::UPDATE);
		case 'r': return letter(Action::RENAME);
		case 'z': return letter(Action::UNDO);
		case 's': return letter(Action::RESTORE);
		default: return false;
		}
	}

	void Menu::PointAt(float x, float y)
	{
		pointer_x = x;
		pointer_y = y;
		if (drag)
			drag(x, y);
	}

	void Menu::Click()
	{
		// The last one is on top.
		for (auto target = targets.rbegin(); target != targets.rend(); ++target)
			if (target->area.Has(pointer_x, pointer_y)) {
				const auto click = target->click;
				click();
				return;
			}
	}

	bool Menu::Over(const Area& area) const
	{
		return !drag && area.Has(pointer_x, pointer_y);
	}

	void Menu::Click(const Area& area, std::function<void()> click)
	{
		targets.push_back({ area, std::move(click) });
	}

	void Menu::Help(const Area& area, const std::string& text)
	{
		if (Over(area))
			help = text;
	}

	void Menu::Button(Canvas& canvas, const Area& area, Action action, const std::string& text, const std::string& key, int code,
		const std::string& about, bool important)
	{
		const auto& look = canvas.look;
		const bool enabled = Enabled(action);
		auto color = important ? look.accent : look.control;
		if (enabled && Over(area))
			color = Mix(color, look.text, 0.12f);
		canvas.Fill(area, enabled ? color : Fade(color, 0.5f), 4);
		const auto words = !enabled ? Fade(look.gray_text, 0.6f) : important ? DARK : look.text;
		const auto font = important ? Font::BOLD : Font::NORMAL;
		if (key.empty() || (code && walking.count(code))) {
			canvas.Text({ area.x + 4, area.y, area.width - 8, area.height }, text, words, font, Align::MIDDLE);
		} else {
			const float key_width = canvas.TextWidth(key, Font::SMALL);
			canvas.Text({ area.x + 8, area.y, area.width - key_width - 22, area.height }, text, words, font);
			canvas.Text({ area.x + area.width - key_width - 8, area.y, key_width + 1, area.height }, key,
				important && enabled ? DARK : Fade(look.gray_text, enabled ? 1.0f : 0.6f), Font::SMALL);
		}
		Help(area, about);
		Click(area, [this, action] { Run(action); });
	}

	void Menu::Switch(Canvas& canvas, const Area& row, bool on)
	{
		const auto& look = canvas.look;
		const Area box{ row.x + row.width - 36, row.y + row.height / 2 - 8, 30, 16 };
		canvas.Fill(box, on ? look.accent : SWITCH_OFF, 8);
		// The knob, which also shows the state without colors.
		canvas.Fill({ box.x + (on ? 17 : 3), box.y + 3, 10, 10 }, on ? DARK : look.text, 4);
	}

	void Menu::Heading(Canvas& canvas, const Area& row, const std::string& text)
	{
		const auto& look = canvas.look;
		canvas.Fill({ row.x, row.y + 1, row.width, row.height - 2 }, Mix(look.background, look.accent, 0.15f));
		canvas.Text({ row.x + 6, row.y, row.width - 12, row.height }, text, look.accent, Font::BOLD);
	}

	void Menu::Checkbox(Canvas& canvas, const Area& row, bool on)
	{
		const auto& look = canvas.look;
		const Area box{ row.x + row.width - 22, row.y + row.height / 2 - 7, 14, 14 };
		if (on) {
			canvas.Fill(box, look.accent);
			canvas.Symbol(box, Icon::CHECK, DARK);
		} else {
			canvas.Border(box, look.gray_text);
		}
	}

	float Menu::Paragraph(Canvas& canvas, const Area& area, const std::string& text, const Color& color, int most_lines)
	{
		const float line_height = 18 + Extra(canvas.look);
		std::string rest = text;
		int lines = 0;
		while (!rest.empty() && lines < most_lines) {
			auto line = rest;
			size_t end = rest.size();
			// The last line gets "..." instead.
			while (lines + 1 < most_lines && canvas.TextWidth(line) > area.width) {
				const auto space = rest.rfind(' ', end - 1);
				if (space == std::string::npos || space == 0)
					break;
				end = space;
				line = rest.substr(0, end);
			}
			canvas.Text({ area.x, area.y + lines * line_height, area.width, line_height }, line, color);
			rest = end < rest.size() ? rest.substr(end + 1) : "";
			++lines;
		}
		return lines * line_height;
	}

	void Menu::DrawScrollbar(Canvas& canvas, Scroll& scroll, float row_height)
	{
		if (scroll.count <= scroll.visible)
			return;
		const auto& look = canvas.look;
		const Area track{ scroll.area.x + scroll.area.width - BAR, scroll.area.y, BAR, scroll.visible * row_height };
		const float length = std::max(track.height * scroll.visible / scroll.count, 20.0f);
		const float way = track.height - length;
		canvas.Fill(track, look.control);
		const Area handle{ track.x, track.y + way * scroll.first / (scroll.count - scroll.visible), BAR, length };
		canvas.Fill(handle, look.gray_text);
		const Area grab{ track.x - 4, track.y, track.width + 8, track.height };
		Click(grab, [this, &scroll, handle, track, way, length] {
			const float held = pointer_y >= handle.y && pointer_y < handle.y + handle.height ? pointer_y - handle.y : length / 2;
			drag = [&scroll, track, way, held](float, float y) {
				scroll.first = static_cast<int>(std::lround((y - held - track.y) / std::max(way, 1.0f) * (scroll.count - scroll.visible)));
				scroll.By(0);
			};
			drag(pointer_x, pointer_y);
		});
	}

	void Menu::DrawNames(Canvas& canvas, const Area& area)
	{
		const auto& look = canvas.look;
		const float row_height = look.row_height;
		list.area = area;
		list.count = static_cast<int>(names.size());
		list.visible = std::max(static_cast<int>(area.height / row_height), 1);
		if (show_selected)
			list.first = std::min(std::max(list.first, selected - list.visible + 1), selected);
		show_selected = false;
		list.By(0);
		const float width = list.count > list.visible ? area.width - BAR - 3 : area.width;
		canvas.Clip(area);
		for (int i = list.first; i < list.count && i < list.first + list.visible; ++i) {
			const Area row{ area.x, area.y + (i - list.first) * row_height, width, row_height };
			const Area box{ row.x, row.y + 1, row.width, row.height - 2 };
			const bool chosen = i == selected;
			if (chosen) {
				canvas.Fill(box, Mix(look.background, look.accent, 0.235f));
				canvas.Fill({ row.x, box.y, 3, box.height }, look.accent);
			} else if (Over(box)) {
				canvas.Fill(box, look.control);
			}
			const bool loaded = actions.LoadedLast(names[i]);
			canvas.Text({ row.x + 9, row.y, row.width - (loaded ? 30.0f : 12.0f), row.height }, names[i], chosen ? look.accent : look.text,
				chosen ? Font::BOLD : Font::NORMAL);
			const Area mark{ row.x + row.width - 20, row.y, 16, row.height };
			if (loaded) {
				canvas.Symbol(mark, Icon::CHECK, look.accent);
				Help(mark, "Loaded: its settings are the ones you loaded last.");
			}
			Click(row, [this, i] {
				message = { true, "" };
				Move(i - selected);
			});
		}
		canvas.Unclip();
		DrawScrollbar(canvas, list, row_height);
	}

	void Menu::DrawPreset(Canvas& canvas, const Area& area)
	{
		const auto& look = canvas.look;
		const float row = look.row_height, line = 18 + Extra(look);
		// The buttons stay at the bottom.
		const float bottom = area.y + area.height - 2 * row - GAP;
		const float half = (area.width - GAP) / 2;
		changes.area = {};

		float y = area.y;
		if (Selected()) {
			Heading(canvas, { area.x, y, area.width, row }, *Selected());
			y += row;
			y += Paragraph(canvas, { area.x + 6, y + 2, area.width - 12, 0 }, summary.contents, look.text, 2) + 2;
			if (!summary.difference.empty()) {
				canvas.Text({ area.x + 6, y, area.width - 12, line }, summary.difference, look.text);
				y += line;
			}
			y += GAP;
		} else {
			y += Paragraph(canvas, { area.x + 6, y + 4, area.width - 12, 0 },
				"No presets yet. Use Save as new to keep your current settings as one.", look.gray_text, 3) + 10;
		}

		const Area toggle{ area.x, y, area.width, row };
		if (Over(toggle))
			canvas.Fill(toggle, Fade(look.control, 0.5f));
		canvas.Text({ toggle.x + 6, y, toggle.width - 48, row }, walking.count('s') ? "Load at start" : "Load at start (S)", look.text);
		Switch(canvas, toggle, actions.Restores());
		Help(toggle, "One switch for all presets: the ones you loaded last are loaded again when the game starts.");
		Click(toggle, [this] { Run(Action::RESTORE); });
		y += row;

		if (Selected() && !summary.changes.empty() && bottom - y >= 2 * row) {
			Heading(canvas, { area.x, y, area.width, row }, "Differences · current -> saved");
			y += row;
			changes.count = static_cast<int>(summary.changes.size());
			changes.visible = std::max(static_cast<int>((bottom - GAP - y) / row), 1);
			changes.area = { area.x, y, area.width, changes.visible * row };
			changes.By(0);
			const float name = std::floor(area.width * 0.52f);
			canvas.Clip(changes.area);
			for (int i = changes.first; i < changes.count && i < changes.first + changes.visible; ++i) {
				const float top = y + (i - changes.first) * row;
				canvas.Text({ area.x + 6, top, name - 10, row }, summary.changes[i].name, look.text);
				canvas.Text({ area.x + name, top, area.width - name - 10, row }, summary.changes[i].value, look.text);
				canvas.Fill({ area.x, top + row - 1, area.width, 1 }, Fade(look.divider, 0.5f));
			}
			canvas.Unclip();
			DrawScrollbar(canvas, changes, row);
		}

		y = bottom;
		Button(canvas, { area.x, y, half, row }, Action::LOAD, "Load", "Enter", 0, "Changes only what's in the preset. Undo brings back what you had.", true);
		Button(canvas, { area.x + half + GAP, y, half, row }, Action::UPDATE, "Update with current", "U", 'u', "Replaces the preset with what you have now. Asks first.");
		y += row + GAP;
		Button(canvas, { area.x, y, half, row }, Action::RENAME, "Rename", "R", 'r', "Gives the preset another name.");
		Button(canvas, { area.x + half + GAP, y, half, row }, Action::REMOVE, "Delete", "Del", 0, "Removes the preset's file. Asks first.");
	}

	void Menu::DrawQuestion(Canvas& canvas, const Area& window)
	{
		if (mode == Mode::LIST)
			return;
		const auto& look = canvas.look;
		// Only the question can be clicked.
		targets.clear();
		help.clear();
		changes.area = {};
		const float row = look.row_height, extra = Extra(look), line = 18 + extra;
		const float title = 28 + extra, width = std::min(380 + 12 * extra, window.width);
		const float body = (Typing() ? line + row + GAP : 2 * line) + (Saving() ? PART_COUNT * row + GAP : 0) + line;
		const float height = title + body + row + 20;
		const Area box{ std::max(std::min(window.x + (window.width - width) / 2, look.width - width), 0.0f),
			std::max(std::min(window.y + (window.height - height) / 2, look.height - height), look.top), width, height };
		canvas.Fill(window, { 0, 0, 0, 0.45f }, 7);
		canvas.Fill(box, look.background, 7);
		canvas.Fill({ box.x, box.y, box.width, title }, look.title, 7);
		const char* const heading = mode == Mode::NEW ? "Save as new" : mode == Mode::RENAME ? "Rename" : mode == Mode::UPDATE ? "Update with current" : "Delete preset";
		canvas.Text({ box.x + 10, box.y, box.width - 40, title }, heading, look.accent, Font::BOLD);
		const Area close{ box.x + box.width - 30, box.y, 30, title };
		canvas.Symbol(close, Icon::CLOSE, Over(close) ? look.text : look.gray_text);
		Click(close, [this] { Run(Action::CANCEL); });

		const float left = box.x + 10, inside = box.width - 20;
		float y = box.y + title + 6;
		if (Typing()) {
			canvas.Text({ left, y, inside, line }, mode == Mode::NEW ? "Name of the new preset:" : "New name:", look.text);
			y += line;
			const Area field{ left, y, inside, row };
			canvas.Fill(field, Mix(look.background, { 0, 0, 0 }, 0.3f), 4);
			canvas.Border(field, look.accent, 4);
			canvas.Text({ field.x + 7, field.y, field.width - 14, field.height }, typed, look.text);
			const float caret = std::min(canvas.TextWidth(typed), field.width - 14);
			canvas.Fill({ field.x + 8 + caret, field.y + field.height / 2 - 8, 1, 16 }, look.accent);
			y += row + GAP;
		} else {
			Paragraph(canvas, { left, y, inside, 0 }, mode == Mode::UPDATE
				? "Update " + *Selected() + " with current settings?"
				: "Delete " + *Selected() + "? This can't be undone.", look.text, 2);
			y += 2 * line;
		}
		if (Saving()) {
			for (int part = 0; part < PART_COUNT; ++part) {
				const Area choice{ left, y, inside, row };
				const bool on = parts & (1u << part);
				if (Over(choice))
					canvas.Fill(choice, look.control);
				canvas.Text({ choice.x + 6, y, choice.width - 70, row }, PART_NAMES[part], look.text);
				canvas.Text({ choice.x + choice.width - 52, y, 24, row }, "F" + std::to_string(part + 1), look.gray_text, Font::SMALL);
				Checkbox(canvas, choice, on);
				canvas.Fill({ choice.x, y + row - 1, choice.width, 1 }, Fade(look.divider, 0.5f));
				Click(choice, [this, part] { parts ^= 1u << part; });
				y += row;
			}
			y += GAP;
		}
		if (!message.ok)
			canvas.Text({ left, y, inside, line }, message.text, look.error);

		const float buttons = box.y + box.height - row - 8, button = (box.width - 24) / 2;
		Button(canvas, { left, buttons, button, row }, Action::CANCEL, "Cancel", "Esc", 0, "");
		Button(canvas, { left + button + 4, buttons, button, row }, Action::OK,
			mode == Mode::NEW ? "Save" : mode == Mode::RENAME ? "Rename" : mode == Mode::UPDATE ? "Update" : "Delete", "Enter", 0, "", true);
		canvas.Border(box, look.border, 7);
	}

	void Menu::Draw(Canvas& canvas)
	{
		if (!open)
			return;
		const auto& look = canvas.look;
		if (look.width <= 0 || look.height <= 0)
			return;
		const float extra = Extra(look), title_height = 28 + extra, footer_height = 8 + 2 * (18 + extra);
		Area window;
		window.width = std::min(place.width, look.width - 2 * EDGE);
		window.height = std::min(place.height, look.height - look.top - 2 * EDGE);
		const float room_x = std::max(look.width - window.width, 1.0f), room_y = std::max(look.height - look.top - window.height, 1.0f);
		window.x = std::max(std::min(place.x, 1.0f), 0.0f) * room_x;
		window.y = look.top + std::max(std::min(place.y, 1.0f), 0.0f) * room_y;
		targets.clear();
		help.clear();

		canvas.Fill(window, look.background, 7);
		const Area title{ window.x, window.y, window.width, title_height };
		canvas.Fill(title, look.title, 7);
		canvas.Text({ title.x + 10, title.y, title.width - 60, title.height }, "Presets", look.text, Font::BOLD);
		Click(title, [this, room_x, room_y, window, top = look.top] {
			const float held_x = pointer_x - window.x, held_y = pointer_y - window.y;
			drag = [this, room_x, room_y, held_x, held_y, top](float x, float y) {
				place.x = std::max(std::min((x - held_x) / room_x, 1.0f), 0.0f);
				place.y = std::max(std::min((y - held_y - top) / room_y, 1.0f), 0.0f);
			};
		});
		const Area close{ title.x + title.width - 30, title.y, 30, title.height };
		canvas.Symbol(close, Icon::CLOSE, Over(close) ? look.text : look.gray_text);
		Help(close, "Closes the menu. Esc does the same.");
		Click(close, [this] { Run(Action::CLOSE); });

		const Area inside{ window.x + PAD, window.y + title_height + PAD, window.width - 2 * PAD,
			window.height - title_height - footer_height - 2 * PAD };
		const float left = std::floor(inside.width * 0.32f);
		canvas.Fill({ inside.x + left + 5, inside.y - PAD, 1, inside.height + 2 * PAD }, look.divider);
		const float row = look.row_height, under = inside.y + inside.height - 2 * row - GAP;
		Heading(canvas, { inside.x, inside.y, left, row }, "Saved presets");
		DrawNames(canvas, { inside.x, inside.y + row, left, under - GAP - inside.y - row });
		Button(canvas, { inside.x, under, left, row }, Action::NEW, "Save as new", "N", 'n', "Saves your current settings as a new preset.", true);
		Button(canvas, { inside.x, under + row + GAP, left, row }, Action::UNDO, "Undo last load", "Z", 'z', "Brings back what you had. Undo again to return.");
		DrawPreset(canvas, { inside.x + left + 11, inside.y, inside.width - left - 11, inside.height });

		DrawQuestion(canvas, window);
		if (mode == Mode::LIST) {
			const Area footer{ window.x, window.y + window.height - footer_height, window.width, footer_height };
			canvas.Fill({ footer.x, footer.y, footer.width, 1 }, look.divider);
			// What happened is more important than what's under the pointer.
			const bool said = !message.text.empty();
			Paragraph(canvas, { footer.x + 10, footer.y + 4, footer.width - 20, 0 },
				said ? message.text : !help.empty() ? help : "Load applies at once. Point at something for help.",
				said ? message.ok ? look.text : look.error : look.gray_text, 2);
		}
		canvas.Border(window, look.border, 7);
		if (mode != Mode::LIST)
			return;

		// The corner at the bottom right changes the size.
		const float right = window.x + window.width, lower = window.y + window.height;
		const Area corner{ right - 16, lower - 16, 18, 18 };
		static constexpr struct { float x, y; } dots[] = { { 7, 7 }, { 11, 7 }, { 7, 11 }, { 15, 7 }, { 11, 11 }, { 7, 15 } };
		for (const auto& dot : dots)
			canvas.Fill({ right - dot.x, lower - dot.y, 2, 2 }, Over(corner) ? look.accent : look.gray_text);
		Click(corner, [this, window, right, lower, width = look.width, height = look.height, top = look.top] {
			const float held_x = right - pointer_x, held_y = lower - pointer_y;
			drag = [this, window, held_x, held_y, width, height, top](float x, float y) {
				const auto fit = [](float size, float min, float room) { return std::round(std::max(std::min(size, room), min)); };
				place.width = fit(x + held_x - window.x, 560, width - EDGE - window.x);
				place.height = fit(y + held_y - window.y, 380, height - EDGE - window.y);
				// The corner at the top left stays where it is.
				place.x = std::max(std::min(window.x / std::max(width - place.width, 1.0f), 1.0f), 0.0f);
				place.y = std::max(std::min((window.y - top) / std::max(height - top - place.height, 1.0f), 1.0f), 0.0f);
			};
		});
	}
}
