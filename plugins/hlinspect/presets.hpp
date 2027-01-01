// Saves what the player tracks and shows, with a name and the map that it's for. They are all in presets.txt in the folder of
// the plugin, and the texts that these functions return are for the player.
#pragma once

#include <map>

#include "track.hpp"

namespace hli::presets
{
	struct Preset
	{
		std::string name;
		// It loads by itself on these maps, with / between them. Can have * for any text. Empty if it only loads when the player chooses it.
		std::string map;
		std::map<std::string, std::string> values; // Variables, and what newer versions of the plugin have saved.
		std::vector<track::Record> monsters;
	};

	void Read();
	const std::vector<Preset>& All();
	const Preset* Find(const std::string& name); // Or null.
	// What was loaded or saved last.
	bool IsLoaded(const Preset& preset);
	bool IsFor(const Preset& preset, const std::string& map);
	// Empty if there's none now.
	std::string CurrentMap();
	std::vector<std::pair<std::string, std::string>> Describe(const Preset& preset);

	// Replaces the one with the same name. A new one is for this map, if the map has none yet.
	std::string Save(const std::string& name);
	std::string Load(const std::string& name);
	std::string Delete(const std::string& name);
	std::string Rename(const std::string& name, const std::string& new_name);
	// Other presets for the same maps aren't for them anymore.
	std::string SetMaps(const std::string& name, const std::string& maps);

	// Call in every frame of the game, after the one of track. Loads the preset of a map that the player enters.
	void Update();
	// Saves where the monsters of the loaded preset have been, so that they are found in the saves from now. Call before the
	// monsters are made anew, and at the end.
	void Learn();
}
