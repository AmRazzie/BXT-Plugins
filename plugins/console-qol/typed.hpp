#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace console
{
	// Whether the command has a password, which shouldn't be written to a file.
	bool IsPrivate(const std::string& command);

	// The commands that the player has typed, which are also in a file with one command on each line.
	class TypedCommands
	{
	public:
		static constexpr size_t MAX_COMMANDS = 500;

		explicit TypedCommands(std::filesystem::path path);

		// A command that's already there moves to the end.
		void Add(const std::string& command);
		// The oldest is first.
		const std::vector<std::string>& All() const { return commands; }

	private:
		std::filesystem::path path;
		std::vector<std::string> commands;
	};
}
