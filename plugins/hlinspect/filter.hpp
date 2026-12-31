// Which monsters hli_npc_track_all, the routes and the sound lines leave out.
#pragma once

#include <initializer_list>

#include "plugin.hpp"

namespace hli::filter
{
	extern const char* const DEFAULTS; // The value of the variable at first.

	std::vector<std::string> Names();
	bool Has(const std::string& name);
	// False if it's there already.
	bool Add(const std::string& name);
	// False if it isn't there.
	bool Remove(const std::string& name);
	void Clear();
	// Keeps the ones that are there.
	void AddDefaults();
	bool Valid(const std::string& name);
	// Upper and lower case are the same, and * is any text.
	bool Matches(const std::string& pattern, const std::string& name);
	bool Matches(const std::string& pattern, std::initializer_list<std::string> names);
	// Call with all the names of the monster. Any of them can be empty.
	bool Excludes(std::initializer_list<std::string> names);
}
