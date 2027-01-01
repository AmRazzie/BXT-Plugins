#pragma once

#include <deque>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace console
{
	struct Moment
	{
		std::string date; // 2026-12-27
		std::string time; // 18:30:05.123
	};

	// From the computer's clock.
	Moment Now();

	struct RecordedLine
	{
		Moment moment;
		std::string text;
	};

	// Remembers the last lines that were printed, also the hidden ones, and can write them to a file.
	class Record
	{
	public:
		static constexpr size_t MAX_LINES = 10000;

		// The folder is made when a file is written.
		explicit Record(std::filesystem::path folder);

		// Text as the game prints it, which can be many lines or a part of one.
		void Print(const std::string& text);
		void AddLine(const std::string& line);
		// Lines from before the first one, without a time. The ones that are already here can be at their end.
		void AddEarlier(std::vector<std::string> earlier);

		const std::deque<RecordedLine>& Lines() const { return lines; }
		// The lines that match, see Matches().
		std::vector<const RecordedLine*> Find(const std::string& text) const;

		// Writes all of them to a new file and returns its path, or an empty path if that failed.
		std::filesystem::path Save() const;

		// Whether new lines are also written to the file of the day.
		void SetLogging(bool value);
		// Makes sure that the lines are in the file. Returns false once after writing has failed.
		bool Update();

	private:
		void Log(const RecordedLine& line);

		std::filesystem::path folder;
		std::deque<RecordedLine> lines;
		std::string waiting;

		bool logging = false, failed = false, told = false, unsaved = false;
		std::ofstream log;
		std::string log_date;
	};
}
