#pragma once

#include <functional>
#include <string>

namespace console
{
	// Puts the pieces that the game prints together into whole lines, and leaves out the hidden ones.
	class Lines
	{
	public:
		using Hides = std::function<bool(const std::string& line)>;
		using Output = std::function<void(const std::string& text)>;

		Lines(Hides hides, Output output);

		void Print(const std::string& text);
		// Prints the start of a line that is still waiting for its end.
		void Flush();

	private:
		// What happened to the start of the line, if it was already printed or hidden.
		enum class Start
		{
			NONE,
			SHOWN,
			HIDDEN,
		};

		void Send(const std::string& text);

		Hides hides;
		Output output;
		std::string waiting;
		// The game marks colored text with a character at its start: 1 also plays a sound, and 2 doesn't.
		char color = 0;
		Start start = Start::NONE;
	};
}
