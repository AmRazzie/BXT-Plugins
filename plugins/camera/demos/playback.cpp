#include "playback.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <utility>

namespace camera
{
	namespace
	{
		constexpr int ENOUGH_MATCHES = 10;
		// In frames. Loading a level is only one or a few.
		constexpr int LONGEST_WAIT = 600;
		constexpr int READY_FRAMES = 3;
		// Slow at the end, so that effects and sounds from before are over.
		constexpr double MIN_STEP = 0.1, LEVEL_STEP = 2;
	}

	ClockFinder::ClockFinder(Read read)
		: read(std::move(read))
	{
	}

	void ClockFinder::Start(const std::vector<uint8_t>& code, uintptr_t engine, size_t engine_size)
	{
		started = true;
		addresses.clear();
		candidates.clear();
		for (size_t i = 0; i + 4 <= code.size(); ++i) {
			uint32_t address;
			std::memcpy(&address, &code[i], 4);
			if (address >= engine && address - engine + sizeof(double) <= engine_size && address % 4 == 0
				&& std::find(addresses.begin(), addresses.end(), address) == addresses.end())
				addresses.push_back(address);
		}
	}

	void ClockFinder::Before()
	{
		// Other plugins or settings can change the time once, so it starts again.
		if (candidates.empty())
			for (const auto address : addresses)
				candidates.push_back({ address, 0, 0 });
		for (auto& candidate : candidates)
			if (!read(candidate.address, &candidate.value, sizeof(double)))
				candidate.value = NAN;
	}

	uintptr_t ClockFinder::After(float passed)
	{
		// Too short to be sure.
		if (!(passed > 0.00001f))
			return 0;
		candidates.erase(std::remove_if(candidates.begin(), candidates.end(), [&](Candidate& candidate) {
			double value;
			if (!read(candidate.address, &value, sizeof(double)) || !(std::abs(value - candidate.value - passed) < 0.000001))
				return true;
			++candidate.matches;
			return false;
		}), candidates.end());
		return candidates.size() == 1 && candidates[0].matches >= ENOUGH_MATCHES ? candidates[0].address : 0;
	}

	bool Playback::Move(float seconds, const State& state)
	{
		if (!moving) {
			target_level = level;
			target_time = state.time;
		}
		target_time += seconds;
		moving = true;
		waited = 0;
		if (seconds >= 0 || restarting || level < target_level || state.time <= target_time)
			return false;
		restarting = true;
		return true;
	}

	bool Playback::MoveTo(int current_level, int new_level, float time, const State& state)
	{
		if (!restarting)
			level = current_level;
		target_level = new_level;
		target_time = time;
		moving = true;
		waited = 0;
		if (restarting || level < target_level || (level == target_level && state.time <= target_time))
			return false;
		restarting = true;
		return true;
	}

	double Playback::Step(double passed, const State& state)
	{
		if (!state.playing) {
			if (!restarting || ++waited > LONGEST_WAIT)
				Reset();
			return passed;
		}
		ready = state.ready ? ready + 1 : 0;
		if (restarting) {
			if (++waited > LONGEST_WAIT)
				Reset();
			return passed;
		}
		if (moving) {
			if (level < target_level)
				return std::max(passed, LEVEL_STEP);
			if (level == target_level) {
				// Gives up if it never gets there.
				const bool loaded = ready >= READY_FRAMES;
				waited = loaded && state.time > last_time ? 0 : waited + 1;
				if (!loaded && waited < LONGEST_WAIT)
					return passed;
				last_time = state.time;
				const double rest = target_time - state.time;
				if (rest > 0.02 && waited < LONGEST_WAIT)
					return std::min(rest, std::max(rest / 20, MIN_STEP));
			}
			moving = false;
		}
		return paused ? 0 : passed;
	}

	void Playback::NewDemo()
	{
		if (!restarting)
			Reset();
	}

	void Playback::NewLevel()
	{
		// A paused demo can't get to another level, so this is another demo.
		if (restarting || (paused && !moving)) {
			paused = paused && restarting;
			level = 0;
		}
		restarting = false;
		ready = waited = 0;
		last_time = 0;
		++level;
	}

	void Playback::Reset()
	{
		paused = moving = restarting = false;
		level = waited = 0;
	}
}
