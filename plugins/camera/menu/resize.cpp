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
		enum Edge { LEFT = 1, RIGHT = 2, TOP = 4, BOTTOM = 8 };

		int EdgesAt(const Area& area, float x, float y)
		{
			constexpr int OUTSIDE = 4, INSIDE = 3;
			const Area around{ area.x - OUTSIDE, area.y - OUTSIDE, area.width + 2 * OUTSIDE, area.height + 2 * OUTSIDE };
			if (!around.Has(x, y))
				return 0;
			// A corner is easier to hit than that.
			constexpr int CORNER = 10;
			const auto near_left = [&](int reach) { return x < area.x + reach; };
			const auto near_right = [&](int reach) { return x >= area.x + area.width - reach; };
			const auto near_top = [&](int reach) { return y < area.y + reach; };
			const auto near_bottom = [&](int reach) { return y >= area.y + area.height - reach; };
			const bool side = near_left(INSIDE) || near_right(INSIDE), end = near_top(INSIDE) || near_bottom(INSIDE);
			const int across = end ? CORNER : INSIDE, along = side ? CORNER : INSIDE;
			return (near_left(across) ? LEFT : near_right(across) ? RIGHT : 0) | (near_top(along) ? TOP : near_bottom(along) ? BOTTOM : 0);
		}
	}

	int Menu::PointedEdges(const Piece*& piece) const
	{
		piece = nullptr;
		if (!Active())
			return 0;
		for (auto it = pieces.rbegin(); it != pieces.rend(); ++it) {
			const int edges = EdgesAt(it->area, mouse_x, mouse_y);
			if (edges) {
				piece = &*it;
				return edges;
			}
			// What is below it isn't under the pointer.
			if (it->area.Has(mouse_x, mouse_y))
				return 0;
		}
		return open ? EdgesAt(panel, mouse_x, mouse_y) : 0;
	}

	bool Menu::HoldEdge()
	{
		const Piece* piece;
		const int edges = PointedEdges(piece);
		if (!edges || ordering)
			return false;
		resized.edges = edges;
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
		if (!resized.edges)
			return;
		const float right = mouse_x - resized.from_x, down = mouse_y - resized.from_y;
		const bool wider = resized.edges & (LEFT | RIGHT), higher = resized.edges & (TOP | BOTTOM);
		const float width = resized.start.width + (resized.edges & LEFT ? -right : wider ? right : 0);
		const float height = resized.start.height + (resized.edges & TOP ? -down : higher ? down : 0);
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
			if (wider)
				size.width = std::min(std::max(width, static_cast<float>(least)), static_cast<float>(canvas.width - 2 * GAP)) / row_height;
			if (higher)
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
		if (!wider) {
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
		area.x = Clamp(resized.edges & LEFT ? start.x + start.width - area.width : start.x, 0, std::max(screen_width - area.width, 0));
		area.y = Clamp(resized.edges & TOP ? start.y + start.height - area.height : start.y, 0, std::max(screen_height - area.height, 0));
		x = Part(static_cast<float>(area.x), screen_width - area.width);
		y = Part(static_cast<float>(area.y), screen_height - area.height);
	}

	void Menu::StopResizing()
	{
		if (!resized.edges)
			return;
		const bool changed = mouse_x != resized.from_x || mouse_y != resized.from_y;
		resized.edges = 0;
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

	void Menu::DrawEdges(Canvas& canvas)
	{
		const Piece* piece = nullptr;
		int edges = resized.edges;
		const Area* area = &panel;
		if (edges) {
			for (const auto& other : pieces)
				if (Resizes(other))
					area = &other.area;
		} else {
			if (dragged >= 0 || moving || moving_buttons || seeking || scrolled || ordering || !drop.choices.empty())
				return;
			edges = PointedEdges(piece);
			if (piece)
				area = &piece->area;
		}
		constexpr int WIDTH = 3;
		if (edges & (LEFT | RIGHT))
			canvas.Fill({ edges & LEFT ? area->x - 1 : area->x + area->width - WIDTH + 1, area->y, WIDTH, area->height }, ACCENT);
		if (edges & (TOP | BOTTOM))
			canvas.Fill({ area->x, edges & TOP ? area->y - 1 : area->y + area->height - WIDTH + 1, area->width, WIDTH }, ACCENT);
	}
}
