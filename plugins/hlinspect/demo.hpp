// Saves what the plugin knows about the game in demos, and has it again when they are played.
//
// The data in a demo starts with one byte for its version. Then there are changes, one after another:
//   1: a new start, with a name that no other start has. Everything from before is forgotten.
//   2: a part of a thing: its kind, number, part, length and contents.
//   3: a thing is gone: its kind and number.
// Only the parts that have changed are saved. To add something, add a new part. Older versions of the plugin skip the parts
// that they don't know. Change the version only if the old parts change.
#pragma once

#include <set>

#include "scene.hpp"

namespace hli::demo
{
	// Call this while the HUD is drawn. While a level loads, frames go on and the server already has the new monsters, but the
	// game crashes if it's asked what the player can see, because the client doesn't have the new map yet.
	void Record();

	// For the events with the same names.
	void OnRecord();
	void OnPlay();
	void OnStop();
	void OnData(const void* data, size_t size);

	// The demo that plays has data from this plugin.
	bool HasData();
	std::vector<Monster> Monsters();
	std::vector<Script> Scripts();

	// The rest of the level. Any of it can be missing.
	struct Level
	{
		std::optional<Vec3> player;
		std::vector<game::Sound> sounds;
		std::vector<Vec3> bigmomma, boxes, nodes, links;
	};
	const Level& TheLevel();

	// What the player chooses to see while the demo plays. The demo can start again, for example to go back in it, so this is
	// remembered by the name of the start.
	std::string Name(const Monster& monster);
	std::string Label(const Monster& monster);
	// From now, or from the recording.
	Choice ChoiceFor(const Monster& monster);
	void Choose(int id, Choice choice);
	void Rename(int id, const std::string& name);
	void ForgetChoices();
	void ForgetChoices(const std::string& type, bool only_hidden);
	void ForgetNames();
	// The scripted sequences with their radius, by id.
	std::set<int>& Radius();
}
