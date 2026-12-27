#pragma once

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <string>
#include <utility>
#include <vector>

namespace camera
{
	// Such as "1:05".
	std::string TimeText(double seconds);
	// From that, or from a number of seconds. Returns -1 if it's something else.
	double ReadTime(const std::string& text);

	// Reads from the file of a demo when each level starts, and how the time in the level goes with the time in the demo.
	// These aren't the same: the time in a level goes on from a save, and it stands still while the game was paused.
	class DemoTimes
	{
	public:
		struct Level
		{
			std::string map;
			double start = 0; // In the demo.
			// Some moments, with the time in the demo and in the level.
			std::vector<std::pair<double, double>> moments;
		};

		// A demo can be big, so it's read in parts. Returns false if there's no such demo.
		bool Open(const std::filesystem::path& path);
		void Read(size_t bytes);
		void ReadAll();
		bool Done() const { return done; }

		const std::vector<Level>& Levels() const { return levels; }
		double Length() const { return length; }
		// From the time in a level to the time in the demo, and back.
		double InDemo(size_t level, double time) const;
		size_t LevelAt(double time) const;
		double InLevel(size_t level, double time) const;
		// The number of the level that plays now, or the number of levels if it isn't known. The same map can be there
		// many times, so it needs a guess.
		size_t Find(const std::string& map, size_t guess, double time) const;

	private:
		bool ReadFrame();
		bool Skip(size_t size);
		void ReadMessage(double time);

		std::ifstream file;
		bool done = true;
		size_t position = 0, end = 0;
		char protocol[4] = {}; // Of the server.
		std::vector<char> message;
		// A demo has parts, and the time starts again in each one. The first is for loading.
		int part = 0;
		double part_start = 0, last = 0, length = 0;
		double in_level = 0, old_time = 0;
		std::vector<Level> levels;
	};
}
