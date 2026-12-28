#pragma once

// Files with everything that went wrong and how long the plugins took, one for each plugin.

#include <condition_variable>
#include <cstddef>
#include <filesystem>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace debugger
{
	// "2026-12-28 04:12:33"
	std::string Now();

	// Whether a line of the console is about something that went wrong.
	bool LooksLikeError(const std::string& line);

	// Writes the files on its own thread, so that the game never waits for the disk.
	class LogFiles
	{
	public:
		explicit LogFiles(std::filesystem::path folder);
		// Waits until everything is written.
		~LogFiles();
		LogFiles(const LogFiles&) = delete;
		LogFiles& operator=(const LogFiles&) = delete;

		// Adds the text to <name>.txt. If the file would get larger than most_bytes, it becomes <name>-old.txt first.
		void Write(const std::string& name, const std::string& text, size_t most_bytes);
		// Whether writing has failed since the last call.
		bool Failed();

	private:
		struct Text
		{
			std::string name, text;
			size_t most_bytes;
		};
		void Run();
		bool Append(const std::string& name, const std::string& text, size_t most_bytes) const;

		const std::filesystem::path folder;
		std::mutex mutex; // For everything below.
		std::condition_variable changed;
		std::vector<Text> waiting;
		size_t left_out = 0;
		bool stop = false;
		bool failed = false;
		std::thread thread; // The last one, because it uses the rest.
	};

	// Leaves out the errors that repeat, for example in every frame, and counts them instead.
	class Repeats
	{
	public:
		// Whether to write the error to this log.
		bool IsNew(const std::string& log, const std::string& error);
		// Lines with the counts, by log. Then all errors are new again.
		std::map<std::string, std::string> Finish();

	private:
		std::map<std::pair<std::string, std::string>, size_t> counts;
	};
}
