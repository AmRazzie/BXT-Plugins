// Reads the monsters, scripted sequences, sounds and nodes from the memory of the game's server library.
#pragma once

#include <cstdint>
#include <optional>

#include "plugin.hpp"

namespace hli::game
{
	// An entity of the server. Its number can belong to another one later, and then this isn't valid anymore.
	struct Entity
	{
		int index = -1, serial = 0;
		int level = Level(); // Loading makes all entities anew.

		static int Level();
		edict_t* Get() const; // Or null.
		bool operator==(const Entity& other) const { return index == other.index && serial == other.serial && level == other.level; }
	};
	// The server has loaded a map or a save, so all entities from before are gone.
	void NewLevel();

	bool ServerActive();
	edict_t* Player();
	float Time(); // Of the server. A save has it, so it's the same every time that the save is loaded.
	Entity Of(const edict_t* edict);
	// A star at the end matches all names that start like that.
	std::vector<Entity> Find(const std::string& classname);
	// By the address of its class in the game's library.
	std::optional<Entity> FromClass(std::uint32_t address);
	std::string String(string_t text);
	// The monster that the player aims at.
	std::optional<Entity> Aimed();
	bool InPvs(const edict_t& entity);
	// How much of the way is free, from 0 to 1. Only the level counts. Also works in demos.
	float Trace(const Vec3& from, const Vec3& to);
	// Where the point is on the screen. Returns false if it's behind the camera.
	bool ToScreen(const Vec3& point, int& x, int& y);

	// The part of a monster's class that's read at once.
	struct Mind
	{
		std::vector<unsigned char> data;
		int state;
		std::uint32_t cine;
		int audible;
	};
	std::optional<Mind> Think(const edict_t& entity);

	struct Schedule
	{
		std::string name;
		std::optional<int> task;
		float data = 0;
	};
	std::optional<Schedule> ScheduleOf(const Mind& mind);
	// Starts with the monster's own place. Empty if it isn't going anywhere.
	std::vector<Vec3> Route(const Mind& mind, const Vec3& origin);

	struct Script
	{
		bool interruptible;
		float radius;
	};
	std::optional<Script> ScriptAt(std::uint32_t address);
	// Can be the monster itself. Nothing if it isn't in a squad.
	std::optional<Entity> Leader(const edict_t& entity);

	// Nihilanth has no schedules or tasks, and does what these tell.
	struct Nihilanth
	{
		int irritation, level, spheres;
	};
	std::optional<Nihilanth> ReadNihilanth(const edict_t& entity);

	struct Sound
	{
		Vec3 origin;
		int kind;
		int volume; // How far it's heard.
	};
	// The ones that monsters can hear now.
	std::vector<Sound> Sounds();
	// Where every sound is, by its number. A monster has the number of the first one that it hears.
	std::vector<Vec3> SoundPlaces();

	struct Graph
	{
		std::vector<Vec3> nodes;
		std::vector<std::uint16_t> pairs; // Two numbers of nodes for each link.
		std::vector<Vec3> links; // The same as places.
		std::vector<Entity> blockers; // Such as doors.
		int version = 0; // Another one if it was read again.
	};
	std::vector<Vec3> Links(const std::vector<Vec3>& nodes, const std::vector<std::uint16_t>& pairs);
	const Graph& Nodes();

	// For hli_status.
	struct Description
	{
		std::string monsters, routes, sounds, nodes, squads, nihilanth;
	};
	Description Describe();
}
