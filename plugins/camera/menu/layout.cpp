#include "layout.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iomanip>
#include <sstream>

namespace camera
{
	namespace
	{
		// The pixels between them, or less than 0 if they overlap.
		int Between(int a, int a_size, int b, int b_size)
		{
			return std::max(b - (a + a_size), a - (b + b_size));
		}

		// Moves it if this is the nearest place until now.
		struct Nearest
		{
			int from, best, place, line = -1;

			Nearest(int from, int reach)
				: from(from), best(reach + 1), place(from)
			{
			}

			void Try(int new_place, int new_line)
			{
				const int distance = std::abs(new_place - from);
				if (distance >= best)
					return;
				best = distance;
				place = new_place;
				line = new_line;
			}
		};
	}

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

	std::string PositionText(float x, float y, int digits)
	{
		std::ostringstream text;
		text << std::fixed << std::setprecision(digits) << x << ' ' << y;
		return text.str();
	}

	float Part(float place, int room)
	{
		return room > 0 ? std::min(std::max(place / room, 0.0f), 1.0f) : 0;
	}

	int PlaceAt(float part, int room)
	{
		return static_cast<int>(std::lround(std::min(std::max(part, 0.0f), 1.0f) * room));
	}

	std::map<std::string, std::vector<std::string>> ReadOrders(const std::string& text)
	{
		std::map<std::string, std::vector<std::string>> orders;
		std::istringstream stream(text);
		for (std::string word; stream >> word;) {
			const auto split = word.find('=');
			if (split == std::string::npos)
				continue;
			auto& names = orders[word.substr(0, split)];
			std::istringstream list(word.substr(split + 1));
			for (std::string name; std::getline(list, name, ',');)
				names.push_back(name);
		}
		return orders;
	}

	std::string OrdersText(const std::map<std::string, std::vector<std::string>>& orders)
	{
		std::string text;
		for (const auto& order : orders) {
			text += (text.empty() ? "" : " ") + order.first + "=";
			for (size_t i = 0; i < order.second.size(); ++i)
				text += (i ? "," : "") + order.second[i];
		}
		return text;
	}

	std::map<std::string, Size> ReadSizes(const std::string& text)
	{
		std::map<std::string, Size> sizes;
		for (const auto& word : ReadOrders(text)) {
			Size size;
			const auto value = word.second.empty() ? "" : word.second.front();
			const auto split = value.find('x');
			if (split == std::string::npos)
				continue;
			// Apart from each other, because "0x7" can also be read as one number.
			std::istringstream width(value.substr(0, split)), rows(value.substr(split + 1));
			if (width >> size.width && rows >> size.rows && size.width >= 0 && size.rows >= 0)
				sizes[word.first] = size;
		}
		return sizes;
	}

	std::string SizesText(const std::map<std::string, Size>& sizes)
	{
		std::ostringstream text;
		text << std::fixed << std::setprecision(1);
		for (const auto& size : sizes)
			if (size.second.width > 0 || size.second.rows > 0)
				text << (text.tellp() > 0 ? " " : "") << size.first << '=' << size.second.width << 'x' << size.second.rows;
		return text.str();
	}

	std::vector<OwnMenu> ReadOwnMenus(const std::string& text)
	{
		constexpr int MOST_COLUMNS = 12;
		std::vector<OwnMenu> menus;
		std::istringstream stream(text);
		for (std::string word; stream >> word;) {
			const auto split = word.find('=');
			if (split == std::string::npos || split == 0)
				continue;
			OwnMenu menu;
			menu.name = word.substr(0, split);
			std::replace(menu.name.begin(), menu.name.end(), '_', ' ');
			std::istringstream rest(word.substr(split + 1));
			char separator;
			if (!(rest >> menu.shown >> separator >> menu.x >> separator >> menu.y >> separator >> menu.columns))
				continue;
			menu.columns = std::min(std::max(menu.columns, 1), MOST_COLUMNS);
			rest >> separator;
			for (std::string button; std::getline(rest, button, ',');)
				menu.buttons.push_back(button);
			menus.push_back(menu);
		}
		return menus;
	}

	std::string OwnMenusText(const std::vector<OwnMenu>& menus)
	{
		std::string text;
		for (const auto& menu : menus) {
			auto name = menu.name;
			for (auto& letter : name)
				if (letter == ' ' || letter == '=')
					letter = '_';
			auto place = PositionText(menu.x, menu.y, 4);
			std::replace(place.begin(), place.end(), ' ', ',');
			text += (text.empty() ? "" : " ") + name + "=" + (menu.shown ? "1," : "0,") + place + "," + std::to_string(menu.columns);
			for (const auto& button : menu.buttons)
				text += "," + button;
		}
		return text;
	}

	bool Overlap(const Area& a, const Area& b)
	{
		return a.x < b.x + b.width && b.x < a.x + a.width && a.y < b.y + b.height && b.y < a.y + a.height;
	}

	int Shared(const Area& a, const Area& b)
	{
		const int width = std::min(a.x + a.width, b.x + b.width) - std::max(a.x, b.x);
		const int height = std::min(a.y + a.height, b.y + b.height) - std::max(a.y, b.y);
		return width > 0 && height > 0 ? width * height : 0;
	}

	Snapped Snap(Area moved, const std::vector<Area>& others, const Area& screen, int reach, int gap)
	{
		Nearest x(moved.x, reach), y(moved.y, reach);
		const int right = screen.width - gap, bottom = screen.height - gap;
		x.Try(gap, gap);
		x.Try(right - moved.width, right);
		x.Try((screen.width - moved.width) / 2, screen.width / 2);
		y.Try(gap, gap);
		y.Try(bottom - moved.height, bottom);
		y.Try((screen.height - moved.height) / 2, screen.height / 2);
		// Far away ones would only be in the way.
		const int close = gap + 2 * reach;
		for (const auto& other : others) {
			const int other_right = other.x + other.width, other_bottom = other.y + other.height;
			if (Between(moved.y, moved.height, other.y, other.height) <= close) {
				x.Try(other.x, other.x);
				x.Try(other_right - moved.width, other_right);
				x.Try(other_right + gap, other_right);
				x.Try(other.x - gap - moved.width, other.x);
			}
			if (Between(moved.x, moved.width, other.x, other.width) <= close) {
				y.Try(other.y, other.y);
				y.Try(other_bottom - moved.height, other_bottom);
				y.Try(other_bottom + gap, other_bottom);
				y.Try(other.y - gap - moved.height, other.y);
			}
		}
		moved.x = x.place;
		moved.y = y.place;
		return { moved, x.line, y.line };
	}

	Area MoveAway(const Area& moved, const Area& other, const Area& screen, int gap)
	{
		Area best = moved;
		int least = -1;
		const Area places[] = {
			{ moved.x, other.y - gap - moved.height, moved.width, moved.height },
			{ moved.x, other.y + other.height + gap, moved.width, moved.height },
			{ other.x - gap - moved.width, moved.y, moved.width, moved.height },
			{ other.x + other.width + gap, moved.y, moved.width, moved.height },
		};
		for (const auto& place : places) {
			if (place.x < 0 || place.y < 0 || place.x + place.width > screen.width || place.y + place.height > screen.height)
				continue;
			const int distance = std::abs(place.x - moved.x) + std::abs(place.y - moved.y);
			if (least >= 0 && distance >= least)
				continue;
			least = distance;
			best = place;
		}
		return best;
	}

	Area AtPlace(int place, int width, int height, const Area& screen, int gap)
	{
		const auto at = [&](int third, int size, int whole) {
			return third == 0 ? gap : third == 1 ? (whole - size) / 2 : whole - size - gap;
		};
		return { at(place % 3, width, screen.width), at(place / 3, height, screen.height), width, height };
	}
}
