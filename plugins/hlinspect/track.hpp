// Remembers the tracked monsters, and the ones that only have a name from the player. Loading a level or a save makes all
// entities anew, so the monsters are found again by what they are and where they've been.
#pragma once

#include <list>
#include <map>
#include <optional>

#include "game.hpp"

namespace hli::track
{
	struct Record
	{
		struct Sample
		{
			Vec3 origin;
			float time;
		};

		game::Entity entity; // Its index is -1 if the monster isn't here.
		Choice choice = Choice::NONE; // Otherwise it only has a name.
		std::string name;

		// These don't change while the monster is alive.
		std::string classname, targetname, globalname, model;
		// These can, but usually tell identical looking monsters apart.
		int body = 0, skin = 0;
		std::map<std::string, std::vector<Sample>> samples; // By map.
		std::string last_map;
		Vec3 last_origin;
	};

	const std::list<Record>& All();
	// The remembered monster of the entity, or null.
	Record* Find(const game::Entity& entity);
	// Call when the server has loaded a map.
	void Loaded();
	// Call in every frame of the game.
	void Update();
	// Returns null if the entity is gone.
	Record* Choose(const game::Entity& entity, Choice choice);
	// Without a name and a choice, there's nothing left to remember, so the record can be gone after these.
	void ForgetChoices();
	// For the monsters with this type or name. Can also be only for the hidden ones.
	void ForgetChoices(const std::string& type, bool only_hidden);
	void Rename(const game::Entity& entity, const std::string& name);
	void Clear();
	// The name of the monster, with a number if there are more with the same one.
	std::string Label(const Record& record);
	// For all monsters. The names are what a demo or the game says.
	std::string PlainLabel(const std::string& name, const std::string& classname, const std::string& targetname);
}
