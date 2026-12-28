#pragma once

#include <filesystem>
#include <set>
#include <string>
#include <vector>

namespace console
{
	// Gets the lines from before the plugin was loaded, which are only in the game's own console. Its command condump
	// writes them to a new file, such as condump000.txt.
	class EarlierLines
	{
	public:
		static constexpr const char* COMMAND = "condump";

		// The folders where the file can be. Call this before running the command.
		void Start(const std::vector<std::filesystem::path>& folders);
		// Returns true when the file is there. It's deleted after reading it, and older files of the player aren't touched.
		bool Read(std::vector<std::string>& lines);

	private:
		std::set<std::filesystem::path> Files() const;

		std::vector<std::filesystem::path> folders;
		std::set<std::filesystem::path> before;
	};
}
