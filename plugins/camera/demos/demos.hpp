#pragma once

#include <ctime>
#include <filesystem>
#include <set>
#include <string>
#include <vector>

namespace camera
{
	struct DemoFile
	{
		std::string name; // For playdemo, with the folders: "runs/run_1".
		// Empty and 0 if the file doesn't say it, for example because it wasn't finished.
		std::string map;
		double seconds = 0;
		std::filesystem::file_time_type time;
		std::time_t Time() const;
	};

	// Such as "today" or "24 Dec". The times are in seconds.
	std::string DayText(std::time_t day, std::time_t now);

	// The demos in a folder and the folders inside of it, with the newest first.
	std::vector<DemoFile> FindDemos(const std::filesystem::path& folder);

	// A folder or a demo in the list.
	struct DemoRow
	{
		std::string name; // Without the folders.
		std::string path;
		int depth = 0;
		int count = 0; // The demos inside, for a folder.
		const DemoFile* file = nullptr; // Not for folders.
	};

	// The folders come first. Only the open ones show what's inside.
	std::vector<DemoRow> DemoTree(const std::vector<DemoFile>& demos, const std::set<std::string>& open);
}
