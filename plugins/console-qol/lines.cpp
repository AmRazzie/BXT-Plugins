#include "lines.hpp"

#include <utility>

namespace console
{
	namespace
	{
		// Some versions of the game have small buffers for printing.
		constexpr size_t MAX_LENGTH = 1000;
		// Seconds.
		constexpr double PAUSE = 0.5;
		constexpr char COLOR_WITH_SOUND = 1, COLOR = 2;
	}

	Lines::Lines(Decide decide, Output output)
		: decide(std::move(decide))
		, output(std::move(output))
	{
	}

	void Lines::Send(const std::string& text, bool highlight)
	{
		for (size_t i = 0; i < text.size(); i += MAX_LENGTH) {
			auto part = text.substr(i, MAX_LENGTH);
			if (color)
				part.insert(part.begin(), color);
			// Play the sound only once.
			if (color == COLOR_WITH_SOUND)
				color = COLOR;
			output(part, highlight);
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

			waiting += '\n';

			if (start == Start::NONE) {
				const auto verdict = decide(waiting.substr(0, waiting.size() - 1), true);
				shown += verdict.before;
				if (!verdict.hide && verdict.highlight) {
					Send(shown);
					shown.clear();
					Send(waiting, true);
				} else if (!verdict.hide) {
					shown += waiting;
				}
			} else if (start == Start::SHOWN) {
				shown += waiting;
			}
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
		const auto text = std::move(waiting);
		waiting.clear();
		bool highlight = false;
		if (start == Start::NONE) {
			const auto verdict = decide(text, false);
			Send(verdict.before);
			highlight = verdict.highlight;
			start = verdict.hide ? Start::HIDDEN : Start::SHOWN;
		}
		if (start == Start::SHOWN)
			Send(text, highlight);
	}

	bool Repeats::Add(const std::string& line, double now, std::string& before)
	{
		if (line == last && !line.empty() && now - time < PAUSE) {
			++hidden;
			time = now;
			return true;
		}
		before = Finish();
		// Empty lines are often used as space.
		if (line.find_first_not_of(" \t\r") != std::string::npos)
			last = line;
		time = now;
		return false;
	}

	std::string Repeats::Check(double now)
	{
		return now - time >= PAUSE ? Finish() : "";
	}

	std::string Repeats::Finish()
	{
		std::string text;
		// One line isn't shorter than the message about it.
		if (hidden == 1)
			text = last + '\n';
		else if (hidden > 1)
			text = "(x" + std::to_string(hidden + 1) + ")\n";
		last.clear();
		hidden = 0;
		return text;
	}
}
