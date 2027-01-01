// Monsters move about 10 times a second, and the game draws their models smoothly between the last two places. This does the
// same as the game's StudioSetUpTransform, so that texts stay with the models.
//
// The step is the time of the monster's last move, from its animtime. Without it, such as in demos from before version 1.6.1,
// the time when the new place is seen has to do.
#pragma once

#include <optional>

#include "plugin.hpp"

namespace hli::smooth
{
	// Nothing if the game doesn't move it in steps. Clients get this time in hundredths of a second.
	std::optional<double> Step(int movetype, double animtime);
	// Where the model of the monster is drawn now. The id can be any number that stays with it. Can be called many times in a
	// frame, such as once for each view.
	Vec3 Origin(int id, const Vec3& origin, std::optional<double> step, double time);
	// The numbers can belong to other monsters from now on.
	void Forget();
}
