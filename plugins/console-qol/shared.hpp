#pragma once

#include <memory>
#include <string>

#include <bxt_plugin.h>

#include "filters.hpp"
#include "record.hpp"
#include "typed.hpp"
#include "window.hpp"

namespace console
{
	extern const bxt_api* api;
	extern bxt_plugin* plugin;

	struct Settings
	{
		bxt_cvar* filter;
		bxt_cvar* combine;
		bxt_cvar* log;
		bxt_cvar* window;
	};
	extern Settings settings;

	extern std::unique_ptr<Filters> filters, highlights;
	extern std::unique_ptr<Record> record;
	// What the game's console shows, without the hidden lines but with the plugin's own messages.
	extern std::unique_ptr<Record> shown;
	extern std::unique_ptr<Window> window;
	extern std::unique_ptr<TypedCommands> typed;
	// If this isn't empty, only lines with this text are shown.
	extern std::string only;
	// While the game writes the lines from before the plugin to a file. What it says about that isn't shown.
	extern bool waiting_for_earlier;

	bool IsOn(bxt_cvar* cvar);
	// Runs a command that was typed in the plugin's own console.
	void RunTyped(const std::string& command);

	// The part in output.cpp, which changes what the game prints.
	void StartOutput();
	void UpdateOutput();
	void StopOutput();
	// For the plugin's own messages, which are never hidden.
	void Say(const std::string& text);
	// Whether the game's messages come to this plugin, as far as it's known.
	bool OutputWorks();
}
