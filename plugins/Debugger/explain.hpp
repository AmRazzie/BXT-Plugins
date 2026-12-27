#pragma once

// Turns the messages of the game, Bunnymod XT and the plugin system into explanations.

#include <optional>
#include <string>
#include <vector>

#include "plugins.hpp"

namespace debugger
{
	struct Explanation
	{
		std::string what; // What happened, in one sentence.
		std::string why;
		std::string fix; // What to do about it.
		std::string code; // Where it is in a script, or empty.
		std::string plugin; // The plugin with the problem, or empty.
		std::string error; // The error itself, for when it isn't in the console just above this.

		// Explanations with the same text are only shown once.
		std::string Text() const;
	};

	// Bunnymod XT's own commands for plugins were called "bxt_plugin_load" and so on before they became "bxt_plugins_load".
	constexpr char NEW_COMMANDS[] = "bxt_plugins_", OLD_COMMANDS[] = "bxt_plugin_";
	// Finds out which names a BunnymodXT-Plugin.dll has. They are new if it can't be read.
	std::string FindCommands(const std::filesystem::path& library);
	// The commands that print the state of all plugins and the name conflict. Before "bxt_plugins_info" was added, the list had both.
	std::string FindStateCommands(const std::filesystem::path& library);
	// Which of the names the explanations use.
	void UseCommands(const std::string& start);
	// The full name of a command, such as "load".
	std::string Command(const std::string& name);

	// Returns nothing if the line isn't an error, or if it's already clear.
	std::optional<Explanation> Explain(const std::string& line, const PluginFolder& folder);

	// The error of one plugin, as the plugin system writes it.
	Explanation ExplainPluginError(const std::string& plugin, const std::string& error, const PluginFolder& folder);

	// For "X is not available." and similar lines of Bunnymod XT. Returns X, or empty for other lines.
	std::string MissingFeature(const std::string& line);

	// For a command that a demo has run. Returns nothing if it doesn't change how the game is controlled.
	std::optional<Explanation> ExplainDemoCommand(const std::string& command);

	struct Listed
	{
		std::string name, version;
		enum { LOADED, SOON, NOT_LOADED, FAILED } state;
		std::string error;
		// Whether the error is in its files, so that the plugin system didn't try to load it.
		bool unusable = false;
	};

	// Reads what the commands from FindStateCommands() print.
	class ListReader
	{
	public:
		void Read(const std::string& line);
		std::vector<Listed> plugins;

	private:
		std::string heading; // In "bxt_plugins_info", the name is in a line above the rest.
	};
}
