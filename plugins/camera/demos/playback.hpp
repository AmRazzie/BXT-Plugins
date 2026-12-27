#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

namespace camera
{
	// Finds the engine's clock, which decides how far a demo is. Bunnymod XT doesn't know where it is, but it has
	// Host_FilterTime(), which adds the passed time to it. So this tries all variables which that function uses.
	class ClockFinder
	{
	public:
		using Read = std::function<bool(uintptr_t address, void* out, size_t size)>;

		explicit ClockFinder(Read read);

		// The code is the start of the function, and the variables are inside of the engine.
		void Start(const std::vector<uint8_t>& code, uintptr_t engine, size_t engine_size);
		bool Started() const { return started; }
		// Before and after the function. Returns the address when it's certain, or 0.
		void Before();
		uintptr_t After(float passed);

	private:
		struct Candidate
		{
			uintptr_t address;
			double value;
			int matches;
		};

		Read read;
		bool started = false;
		std::vector<uintptr_t> addresses;
		std::vector<Candidate> candidates;
	};

	// Pauses a demo and moves in it. A demo can't go back, so then it starts again and goes forward to the right place.
	class Playback
	{
	public:
		struct State
		{
			bool playing = false; // A demo.
			bool ready = false; // It's not loading, and the time is right.
			float time = 0; // The time in the level.
		};

		void Pause() { paused = !paused; }
		bool Paused() const { return paused; }
		bool Moving() const { return moving || restarting; }
		// Seconds below 0 go back. Returns true if the demo has to start again.
		bool Move(float seconds, const State& state);
		// To a time in one of the levels. The first level is 1. Also returns true if the demo has to start again.
		bool MoveTo(int current_level, int new_level, float time, const State& state);
		int Level() const { return level; }
		// How far the demo goes in this frame.
		double Step(double passed, const State& state);

		// Another demo starts, also while this one moves.
		void Stop() { Reset(); }
		// The player started a demo.
		void NewDemo();
		// A demo can have many levels.
		void NewLevel();

	private:
		void Reset();

		bool paused = false, moving = false, restarting = false;
		int level = 0, waited = 0, ready = 0;
		int target_level = 0;
		float target_time = 0, last_time = 0;
	};
}
