// Lists of types and names, for the monsters that are tracked by their type and the ones that hli_npc_track_all leaves out.
#pragma once

#include <initializer_list>

#include "plugin.hpp"

namespace hli::filter
{
	extern const char* const DEFAULTS; // What is left out at first.

	// All of it is in one variable, so that it's remembered after restarting the game.
	class List
	{
	public:
		explicit List(bxt_cvar*& cvar) : cvar(cvar) {}

		std::vector<std::string> Names() const;
		bool Has(const std::string& name) const;
		// False if it's there already.
		bool Add(const std::string& name);
		// False if it isn't there.
		bool Remove(const std::string& name);
		void RemoveMatching(const std::string& name);
		void Clear();
		// Call with all the names of the monster. Any of them can be empty.
		bool Matches(std::initializer_list<std::string> names);

	private:
		bxt_cvar*& cvar;
		// This is asked for every monster in every frame, and the variable rarely changes.
		std::string parsed_from;
		std::vector<std::string> parsed;

		void Save(const std::vector<std::string>& names);
	};

	extern List types, left_out;

	// Keeps the ones that are there.
	void AddDefaults();
	bool HasDefaults();
	bool Valid(const std::string& name);
	// Several names of maps, with / between them.
	std::vector<std::string> Maps(const std::string& maps);
	bool MatchesMap(const std::string& maps, const std::string& map);
	// Upper and lower case are the same, and * is any text.
	bool Matches(const std::string& pattern, const std::string& name);
	bool Matches(const std::string& pattern, std::initializer_list<std::string> names);
}
