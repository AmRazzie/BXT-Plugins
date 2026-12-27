#include "lines.hpp"

#include <utility>

namespace console
{
	namespace
	{
		// Some versions of the game have small buffers for printing.
		constexpr size_t MAX_LENGTH = 1000;
		constexpr char COLOR_WITH_SOUND = 1, COLOR = 2;
	}

	Lines::Lines(Hides hides, Output output)
		: hides(std::move(hides))
		, output(std::move(output))
	{
	}

	void Lines::Send(const std::string& text)
	{
		for (size_t i = 0; i < text.size(); i += MAX_LENGTH) {
			auto part = text.substr(i, MAX_LENGTH);
			if (color)
				part.insert(part.begin(), color);
			// Play the sound only once.
			if (color == COLOR_WITH_SOUND)
				color = COLOR;
			output(part);
		}
	}

	void Lines::Print(const std::string& text)
	{
		if (text.empty())
			return;

		const char first = text[0];
		const char new_color = first == COLOR_WITH_SOUND || first == COLOR ? first : 0;
		if (new_color != color)
			Flush();
		color = new_color;

		std::string shown;
		for (size_t i = new_color ? 1 : 0; i < text.size();) {
			const auto end = text.find('\n', i);
			if (end == std::string::npos) {
				waiting += text.substr(i);
				break;
			}
			waiting += text.substr(i, end - i);
			i = end + 1;

			const bool hidden = start == Start::HIDDEN || (start == Start::NONE && hides(waiting));
			if (!hidden)
				shown += waiting + '\n';
			waiting.clear();
			start = Start::NONE;
		}
		Send(shown);

		if (waiting.size() >= MAX_LENGTH)
			Flush();
	}

	void Lines::Flush()
	{
		if (waiting.empty())
			return;
		if (start == Start::NONE)
			start = hides(waiting) ? Start::HIDDEN : Start::SHOWN;
		const auto text = std::move(waiting);
		waiting.clear();
		if (start == Start::SHOWN)
			Send(text);
	}
}
