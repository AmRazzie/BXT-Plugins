#pragma once

#include <functional>
#include <string>

namespace console
{
	// What to do with a line.
	struct Verdict
	{
		bool hide = false;
		bool highlight = false;
		// Text to print before it.
		std::string before;
	};

	// Puts the pieces that the game prints together into whole lines, and changes or leaves out some of them.
	class Lines
	{
	public:
		// The line isn't complete if the game hasn't ended it yet. Then this isn't called again for the rest of it.
		using Decide = std::function<Verdict(const std::string& line, bool complete)>;
		using Output = std::function<void(const std::string& text, bool highlight)>;

		Lines(Decide decide, Output output);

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

		void Send(const std::string& text, bool highlight = false);

		Decide decide;
		Output output;
		std::string waiting;
		// The game marks colored text with a character at its start: 1 also plays a sound, and 2 doesn't.
		char color = 0;
		Start start = Start::NONE;
	};

	// Counts lines that are printed many times in a row, so they can be shown only once. If the same line comes again
	// after a pause, it's printed again, because then it's usually the answer to something that the player did.
	class Repeats
	{
	public:
		// Times are in seconds. Returns true if the line doesn't have to be printed. Otherwise the text comes before it.
		bool Add(const std::string& line, double now, std::string& before);
		// The text to print if there's been a pause.
		std::string Check(double now);
		// Ends the counting and returns the text to print, which can be empty.
		std::string Finish();

	private:
		std::string last;
		unsigned hidden = 0;
		double time = 0;
	};
}
