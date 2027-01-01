#include "window.hpp"

#include <algorithm>

#include "filters.hpp"

namespace console
{
	namespace
	{
		LineKind KindOf(const std::string& line)
		{
			if (!line.empty() && line[0] == ']')
				return LineKind::TYPED;
			for (const auto text : { "unknown command", "error", "can't", "couldn't", "could not", "cannot", "failed" })
				if (Matches(line, text))
					return LineKind::PROBLEM;
			return LineKind::NORMAL;
		}
	}

	void Window::Open()
	{
		open = true;
		scroll = 0;
		back = 0;
	}

	void Window::SetInput(const std::string& text)
	{
		input = text.substr(0, MAX_INPUT);
		caret = input.size();
	}

	std::string Window::Press(Key key, const std::vector<std::string>& typed)
	{
		switch (key) {
		case Key::LEFT:
			caret -= caret > 0;
			break;
		case Key::RIGHT:
			caret += caret < input.size();
			break;
		case Key::HOME:
			caret = 0;
			break;
		case Key::END:
			caret = input.size();
			break;
		case Key::BACKSPACE:
			if (caret > 0)
				input.erase(--caret, 1);
			break;
		case Key::DELETE_NEXT:
			if (caret < input.size())
				input.erase(caret, 1);
			break;
		case Key::OLDER:
			if (back < typed.size()) {
				if (back == 0)
					draft = input;
				++back;
				SetInput(typed[typed.size() - back]);
			}
			break;
		case Key::NEWER:
			if (back > 0) {
				--back;
				SetInput(back > 0 && back <= typed.size() ? typed[typed.size() - back] : draft);
			}
			break;
		case Key::PAGE_UP:
			Scroll(static_cast<int>(page));
			break;
		case Key::PAGE_DOWN:
			Scroll(-static_cast<int>(page));
			break;
		case Key::ENTER: {
			const auto command = input;
			SetInput("");
			back = 0;
			scroll = 0;
			return command.find_first_not_of(' ') == std::string::npos ? "" : command;
		}
		case Key::CLOSE:
			Close();
			break;
		}
		return "";
	}

	void Window::Type(const std::string& text)
	{
		for (const char c : text) {
			if (c == '\r' || c == '\n' || input.size() >= MAX_INPUT)
				break;
			if (static_cast<unsigned char>(c) >= ' ' && c != 127)
				input.insert(caret++, 1, c);
		}
	}

	void Window::Scroll(int rows)
	{
		// Rows() knows how far it can go.
		if (rows < 0 && scroll < static_cast<size_t>(-rows))
			scroll = 0;
		else
			scroll += rows;
	}

	std::vector<Row> Window::Rows(size_t columns, size_t count)
	{
		columns = std::max<size_t>(columns, 1);
		page = std::max<size_t>(count, 2) - 1;

		// From the last one, because there can be thousands of lines above.
		std::vector<Row> rows;
		const auto& all = lines.Lines();
		for (auto line = all.rbegin(); line != all.rend() && rows.size() < scroll + count; ++line) {
			const auto kind = KindOf(line->text);
			const auto parts = std::max<size_t>((line->text.size() + columns - 1) / columns, 1);
			for (auto part = parts; part-- > 0;)
				rows.push_back({ part == 0 ? line->moment.time.substr(0, 8) : "", line->text.substr(part * columns, columns), kind });
		}
		scroll = std::min(scroll, rows.size() > count ? rows.size() - count : 0);
		rows.erase(rows.begin(), rows.begin() + scroll);
		if (rows.size() > count)
			rows.resize(count);
		std::reverse(rows.begin(), rows.end());
		return rows;
	}
}
