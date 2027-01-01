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
			float from, until; // When it was there.
		};

		game::Entity entity; // Its index is -1 if the monster isn't here.
		Choice choice = Choice::NONE; // Otherwise it only has a name.
		std::string name;

		// These don't change while the monster is alive.
		std::string classname, targetname, globalname, model;
		// These can, but usually tell identical looking monsters apart.
		int body = 0, skin = 0;
		std::map<std::string, std::vector<Sample>> samples; // By map.
		// Entities have numbers in the order that they were made. A save doesn't have them, and loading one makes the numbers after
		// a missing entity smaller, but the order stays.
		struct Number
		{
			int number;
			int place, count; // Its place between the ones that look the same, from 1.

			bool operator==(const Number& other) const { return number == other.number && place == other.place && count == other.count; }
		};
		std::map<std::string, std::vector<Number>> numbers; // By map. The newest is last.
		std::string last_map; // Empty if it's from a preset and wasn't here yet.
		Vec3 last_origin;
		bool came_along = false; // It changed the level with the player.

		int id = 0; // No other record has it.
		int in_preset = -1; // Its number in the loaded preset.
		bool guessed = false; // It's only found because no other monster like that is here.
		bool has_news = false; // It has been somewhere since the preset was last told.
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
	// The remembered monsters that aren't found here and could be this one.
	std::vector<const Record*> CouldBe(const game::Entity& entity);
	// The player says that the entity is the remembered monster.
	void Recognize(int id, const game::Entity& entity);
	void Forget(int id);

	// For presets: the monsters that have been on one of the maps, with less places. No text is all maps.
	std::vector<Record> Copy(const std::string& maps);
	// Forgets the monsters of this map and of the maps that the new ones have been on, and remembers the new ones instead. The
	// ones that came here with the player can stay.
	void Replace(const std::vector<Record>& saved, bool keep_company);
	// The monsters of the loaded preset that have been somewhere since the last time.
	std::vector<Record> News(const std::string& maps);
	// The name of the monster, with a number if there are more with the same one.
	std::string Label(const Record& record);
	// For all monsters. The names are what a demo or the game says.
	std::string PlainLabel(const std::string& name, const std::string& classname, const std::string& targetname);
}
