#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "record.hpp"

namespace console
{
	enum class Key
	{
		LEFT,
		RIGHT,
		HOME,
		END,
		BACKSPACE,
		DELETE_NEXT,
		OLDER,
		NEWER,
		PAGE_UP,
		PAGE_DOWN,
		ENTER,
		CLOSE,
	};

	enum class LineKind
	{
		NORMAL,
		TYPED,
		PROBLEM,
	};

	// A line as it's drawn. Long lines from the game take several of these.
	struct Row
	{
		std::string time;
		std::string text;
		LineKind kind;
	};

	// The plugin's own console, without the parts that need the game or Windows.
	class Window
	{
	public:
		static constexpr size_t MAX_INPUT = 250;

		explicit Window(const Record& lines) : lines(lines) {}

		bool IsOpen() const { return open; }
		void Open();
		void Close() { open = false; }

		// Returns the command to run, or an empty text.
		std::string Press(Key key, const std::vector<std::string>& typed);
		// Text from the keyboard or the clipboard, up to the end of its first line.
		void Type(const std::string& text);
		// Up is positive.
		void Scroll(int rows);

		const std::string& Input() const { return input; }
		size_t Caret() const { return caret; }

		// The last rows that fit, or earlier ones after scrolling. The first one is the highest.
		std::vector<Row> Rows(size_t columns, size_t count);

	private:
		void SetInput(const std::string& text);

		const Record& lines;
		bool open = false;
		std::string input;
		size_t caret = 0;
		size_t scroll = 0, page = 1;
		// How far back in the typed commands the player is, and what was written before that.
		size_t back = 0;
		std::string draft;
	};
}
