// What the plugin shows, as plain structs. They come from the running game here, and from a demo in demo.cpp.
#pragma once

#include <optional>

#include "game.hpp"

namespace hli
{
	struct Monster
	{
		int id = 0; // The same as the index in the game. Demos have their own numbers, which stay the same.
		int index = 0;
		game::Entity entity; // Not in demos.
		std::string classname, targetname; // The second one can be empty, here and below.
		Vec3 origin, mins, maxs;
		bool dead = false;
		std::optional<double> step; // When it moved, for smooth.cpp.

		// Only if the plugin knows this version of the game.
		std::optional<int> state;
		std::optional<Vec3> angles;
		std::optional<std::string> schedule;
		std::optional<int> task;
		float task_data = 0;
		std::optional<bool> interruptible, pvs;
		std::vector<Vec3> route; // Starts at the monster.
		std::optional<Vec3> script; // Where its scripted sequence is.
		std::optional<Vec3> sound; // Where the sound is that it hears.
		std::optional<int> leader; // The index of the leader of its squad.
		std::optional<game::Nihilanth> nihilanth;
		std::optional<unsigned> spawnflags;

		// From the player. The label is only there for the ones that were tracked while recording.
		std::string name, label;
	};

	struct Script
	{
		int id = 0, index = 0;
		game::Entity entity;
		std::string targetname;
		Vec3 origin;
		std::optional<bool> interruptible;
		std::optional<float> radius;
	};

	namespace scene
	{
		// What's needed, because reading everything takes longer.
		struct Want
		{
			bool mind = false, route = false, script = false, sound = false, squad = false;
		};

		std::vector<Monster> Monsters(const Want& want);
		// One of them. Returns nothing if it's gone.
		std::optional<Monster> One(const game::Entity& entity, const Want& want);
		std::vector<Script> Scripts();
		// The things in the way of the links between the nodes, as pairs of corners.
		std::vector<Vec3> NodeBoxes(const game::Graph& graph);
		// The nodes for Gonarch.
		std::vector<Vec3> BigMomma();
	}
}
