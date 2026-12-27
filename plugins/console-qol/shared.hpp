#pragma once

#include <memory>
#include <string>

#include <bxt_plugin.h>

#include "filters.hpp"
#include "record.hpp"
#include "typed.hpp"

namespace console
{
	extern const bxt_api* api;
	extern bxt_plugin* plugin;

	struct Settings
	{
		bxt_cvar* filter;
		bxt_cvar* combine;
		bxt_cvar* log;
	};
	extern Settings settings;

	extern std::unique_ptr<Filters> filters, highlights;
	extern std::unique_ptr<Record> record;
	extern std::unique_ptr<TypedCommands> typed;
	// If this isn't empty, only lines with this text are shown.
	extern std::string only;

	bool IsOn(bxt_cvar* cvar);

	// The part in output.cpp, which changes what the game prints.
	void StartOutput();
	void UpdateOutput();
	void StopOutput();
	// For the plugin's own messages, which are never hidden.
	void Say(const std::string& text);
	// Whether the game's messages come to this plugin, as far as it's known.
	bool OutputWorks();
}
