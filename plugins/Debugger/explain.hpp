#pragma once

// Turns the messages of the game, Bunnymod XT and the plugin system into explanations.

#include <optional>
#include <string>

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

	// Returns nothing if the line isn't an error, or if it's already clear.
	std::optional<Explanation> Explain(const std::string& line, const PluginFolder& folder);

	// The error of one plugin, as the plugin system writes it.
	Explanation ExplainPluginError(const std::string& plugin, const std::string& error, const PluginFolder& folder);

	// For "X is not available." and similar lines of Bunnymod XT. Returns X, or empty for other lines.
	std::string MissingFeature(const std::string& line);

	// For a command that a demo has run. Returns nothing if it doesn't change how the game is controlled.
	std::optional<Explanation> ExplainDemoCommand(const std::string& command);

	// A line of bxt_plugin_list.
	struct Listed
	{
		std::string name, version;
		enum { LOADED, UNLOADED, NOT_LOADED, FAILED } state;
		std::string error;
	};
	std::optional<Listed> ReadListLine(const std::string& line);
}
