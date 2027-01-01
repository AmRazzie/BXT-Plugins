#include "smooth.hpp"

#include <algorithm>
#include <map>

namespace hli::smooth
{
	namespace
	{
		constexpr double THINK = 0.1; // Seconds between the moves of a monster.
		constexpr double LOST = 0.3; // After this long without being shown, the old place is of no use.
		constexpr double FORGOTTEN = 1; // The game doesn't finish older moves.
		constexpr double FURTHEST = 2; // The next move can come a bit late, and the model goes on until then.
		constexpr float JUMP = 128; // Nothing walks this far at once, so it was teleported.

		struct Move
		{
			Vec3 from, to;
			double start, seconds;
			std::optional<double> step;
			double seen;
		};
		std::map<int, Move> moves;
	}

	std::optional<double> Step(int movetype, double animtime)
	{
		if (movetype != MOVETYPE_STEP)
			return std::nullopt;
		return std::floor(animtime * 100) / 100;
	}

	Vec3 Origin(int id, const Vec3& origin, std::optional<double> step, double time)
	{
		const auto found = moves.find(id);
		if (found == moves.end() || time < found->second.seen || time - found->second.seen > LOST) {
			moves[id] = { origin, origin, step.value_or(time), THINK, step, time };
			return origin;
		}
		auto& move = found->second;
		move.seen = time;

		if (step ? step != move.step : origin != move.to) {
			const double start = step.value_or(time), seconds = start - move.start;
			// What stood still isn't slow now.
			move.seconds = seconds > 0 && seconds <= LOST ? seconds : THINK;
			move.from = (origin - move.to).Length() > JUMP ? origin : move.to;
			move.to = origin;
			move.start = start;
			move.step = step;
		} else if (origin != move.to) {
			// Something else moved it, such as a teleporter.
			move.from = move.to = origin;
		}

		// The game then draws the model at the older place. It's the same one, unless the last thing it did was to move.
		if (time - move.start >= FORGOTTEN)
			return step ? move.from : origin;
		// Without the step it isn't known when the monster stops, so the text doesn't go further than it.
		const double part = std::min(std::max((time - move.start) / move.seconds, 0.0), step ? FURTHEST : 1);
		return move.from + (move.to - move.from) * static_cast<float>(part);
	}

	void Forget()
	{
		moves.clear();
	}
}
