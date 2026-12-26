#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace camera
{
	struct DemoFile
	{
		std::string name; // For playdemo.
		// Empty and 0 if the file doesn't say it, for example because it wasn't finished.
		std::string map;
		double seconds = 0;
		std::filesystem::file_time_type time;
	};

	// The demos in a folder, with the newest first.
	std::vector<DemoFile> FindDemos(const std::filesystem::path& folder);
}
