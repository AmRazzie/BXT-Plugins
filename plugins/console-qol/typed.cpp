#include "typed.hpp"

#include <algorithm>
#include <fstream>
#include <utility>

#include "filters.hpp"

namespace console
{
	bool IsPrivate(const std::string& command)
	{
		return Matches(command, "password") || Matches(command, "rcon");
	}

	TypedCommands::TypedCommands(std::filesystem::path path)
		: path(std::move(path))
	{
		std::ifstream file(this->path);
		for (std::string line; std::getline(file, line);) {
			if (!line.empty() && line.back() == '\r')
				line.pop_back();
			if (!line.empty())
				commands.push_back(line);
		}
	}

	void TypedCommands::Add(const std::string& text)
	{
		const auto begin = text.find_first_not_of(" \t\r\n");
		if (begin == std::string::npos)
			return;
		const auto command = text.substr(begin, text.find_last_not_of(" \t\r\n") - begin + 1);
		// Without the commands for the history itself, so the numbers in its list stay the same while the player uses it.
		if (IsPrivate(command) || command.find_first_of("\r\n") != std::string::npos
			|| command.compare(0, 19, "bxt_console_history") == 0)
			return;

		commands.erase(std::remove(commands.begin(), commands.end(), command), commands.end());
		commands.push_back(command);
		if (commands.size() > MAX_COMMANDS)
			commands.erase(commands.begin(), commands.end() - MAX_COMMANDS);

		std::ofstream file(path);
		for (const auto& entry : commands)
			file << entry << '\n';
	}
}
