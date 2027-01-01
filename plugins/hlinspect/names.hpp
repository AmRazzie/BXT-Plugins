// The names of numbers in the game.
#pragma once

#include <string>
#include <vector>

namespace hli
{
	std::string StateName(int state);
	std::string TaskName(int task);
	std::string SoundName(int kind);

	struct Flag
	{
		unsigned value;
		std::string name;
	};
	// The spawn flags that are set, from the smallest.
	std::vector<Flag> SpawnFlags(const std::string& classname, unsigned flags);
	// Whether this monster can be in a squad. Further is how much later its squad is in the memory, in Opposing Force.
	bool CanBeInSquad(const std::string& classname, int& further);
}
