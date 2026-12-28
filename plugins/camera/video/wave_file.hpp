#pragma once

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <vector>

namespace camera
{
	// Writes the sound of a video to its own file, with a left and a right side.
	class WaveFile
	{
	public:
		// These return false if the file can't be written.
		bool Open(const std::filesystem::path& path, int rate);
		bool Write(const std::vector<int16_t>& samples);
		// Without this, programs don't know how long it is.
		bool Close();

	private:
		std::ofstream file;
		int rate = 0;
		uint32_t bytes = 0;

		void WriteStart();
	};
}
