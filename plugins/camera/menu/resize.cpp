// Changes the size of the menu and of what is pinned, by dragging their edges.

#include "actions.hpp"
#include "layout.hpp"
#include "style.hpp"

#include <algorithm>
#include <cmath>

namespace camera
{
	namespace
	{
		// The corner at the bottom right, which is the only place that changes the size.
		bool AtCorner(const Area& area, float x, float y)
		{
			constexpr int SIZE = 16, OUTSIDE = 2;
			const Area corner{ area.x + area.width - SIZE, area.y + area.height - SIZE, SIZE + OUTSIDE, SIZE + OUTSIDE };
			return corner.Has(x, y);
		}
	}

	bool Menu::PointedCorner(const Piece*& piece) const
	{
		piece = nullptr;
		if (!Active())
			return false;
		for (auto it = pieces.rbegin(); it != pieces.rend(); ++it) {
			if (AtCorner(it->area, mouse_x, mouse_y)) {
				piece = &*it;
				return true;
			}
			// What is below it isn't under the pointer.
			if (it->area.Has(mouse_x, mouse_y))
				return false;
		}
		return open && AtCorner(panel, mouse_x, mouse_y);
	}

	bool Menu::HoldCorner()
	{
		const Piece* piece;
		if (!PointedCorner(piece) || ordering)
			return false;
		resized.held = true;
		resized.menu = !piece;
		resized.what = piece ? piece->what : Piece::BLOCK;
		resized.own = piece ? piece->own : -1;
		resized.start = piece ? piece->area : panel;
		resized.from_x = mouse_x;
		resized.from_y = mouse_y;
		return true;
	}

	// This only changes how many columns and rows there are. The areas follow from these, like without resizing.
	void Menu::Resize(Canvas& canvas)
	{
		if (!resized.held)
			return;
		const float right = mouse_x - resized.from_x, down = mouse_y - resized.from_y;
		const float width = resized.start.width + right, height = resized.start.height + down;
		if (right == 0 && down == 0)
			return;

		const bool demos = !resized.menu && resized.what == Piece::DEMOS;
		if (resized.menu || demos) {
			constexpr int LEAST_ROWS = 2;
			auto sizes = ReadSizes(actions.Sizes());
			auto& size = sizes[demos ? "demos" : "menu"];
			int others = panel_others, least = least_width;
			for (const auto& piece : pieces)
				if (demos && piece.what == Piece::DEMOS) {
					others = piece.area.height - piece.rows * row_height;
					least = SymbolsWidth() + 2 * GAP;
				}
			if (right != 0)
				size.width = std::min(std::max(width, static_cast<float>(least)), static_cast<float>(canvas.width - 2 * GAP)) / row_height;
			if (down != 0)
				size.rows = std::max(static_cast<int>(std::lround((height - others) / row_height)), LEAST_ROWS);
			const auto text = SizesText(sizes);
			if (text != actions.Sizes())
				actions.SetSizes(text);
			return;
		}

		// These have as many buttons in a row as there's room for.
		const float button = static_cast<float>(ButtonsWidth(canvas) - 2 * GAP) / COLUMNS;
		const bool block = resized.what == Piece::BLOCK, is_own = resized.what == Piece::OWN;
		const int count = static_cast<int>(resized.what == Piece::CONTROLS ? CommonButtons().size() : is_own ? ButtonsOfOwn(resized.own).size() : ShownButtons().size());
		int columns = static_cast<int>(std::lround((width - 2 * GAP) / button));
		// The way that the mouse went further decides, as the corner goes both ways.
		if (std::abs(down) > std::abs(right)) {
			// The line above the buttons, which can be two, isn't one of theirs.
			const int others = 3 * GAP + row_height - 4 + (block ? GAP - 2 : 0);
			const int both = count + (block ? static_cast<int>(CommonButtons().size()) : 0);
			const int button_rows = std::max(static_cast<int>(std::lround((height - others) / (row_height + 4))), 1);
			columns = (both + button_rows - 1) / button_rows;
		}
		columns = Clamp(columns, 1, std::max(count, 1));
		if (is_own) {
			if (own[resized.own].columns != columns) {
				own[resized.own].columns = columns;
				SaveOwn();
			}
		} else if (block) {
			auto sizes = ReadSizes(actions.Sizes());
			sizes["block"].width = static_cast<float>(columns);
			actions.SetSizes(SizesText(sizes));
		} else if (actions.Columns(resized.what == Piece::CONTROLS) != columns) {
			actions.SetColumns(resized.what == Piece::CONTROLS, columns);
		}
	}

	void Menu::PutResized(Area& area, float& x, float& y) const
	{
		const auto& start = resized.start;
		// The corner at the top left stays where it is.
		area.x = Clamp(start.x, 0, std::max(screen_width - area.width, 0));
		area.y = Clamp(start.y, 0, std::max(screen_height - area.height, 0));
		x = Part(static_cast<float>(area.x), screen_width - area.width);
		y = Part(static_cast<float>(area.y), screen_height - area.height);
	}

	void Menu::StopResizing()
	{
		if (!resized.held)
			return;
		const bool changed = mouse_x != resized.from_x || mouse_y != resized.from_y;
		resized.held = false;
		if (!changed)
			return;
		if (resized.menu) {
			constexpr int DIGITS = 4;
			actions.SetPosition(PositionText(panel_x, panel_y, DIGITS));
			return;
		}
		held_piece = resized.what;
		held_own = resized.own;
		SaveButtons();
	}

	// Small dots in the corner, as in the other plugins' menus. The piece is null for the menu itself.
	void Menu::DrawCorner(Canvas& canvas, const Piece* piece)
	{
		if (!Active())
			return;
		const Area& area = piece ? piece->area : panel;
		const Piece* pointed = nullptr;
		const bool held = resized.held ? (piece ? Resizes(*piece) : resized.menu)
			: drop.choices.empty() && PointedCorner(pointed) && pointed == piece;
		const float right = static_cast<float>(area.x + area.width), lower = static_cast<float>(area.y + area.height);
		static constexpr struct { float x, y; } DOTS[] = { { 7, 7 }, { 11, 7 }, { 7, 11 }, { 15, 7 }, { 11, 11 }, { 7, 15 } };
		for (const auto& dot : DOTS)
			canvas.Fill({ right - dot.x, lower - dot.y, 2, 2 }, held ? ACCENT : GRAY);
	}
}
