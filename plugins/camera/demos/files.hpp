// Changes the files of demos.
#pragma once

#include <filesystem>
#include <string>

namespace camera
{
	// The folder is the one of the game, and a demo has its folders in the name. They return what's wrong, or an empty text.
	std::string RenameDemoFile(const std::filesystem::path& folder, const std::string& demo, const std::string& name);
	// To the recycle bin of Windows.
	std::string DeleteDemoFile(const std::filesystem::path& folder, const std::string& demo);
}
