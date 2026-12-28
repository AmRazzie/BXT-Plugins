// Changes the files of demos.
#pragma once

#include <filesystem>
#include <string>

namespace camera
{
	// The folder is the one of the game, and a demo has its folders in the name. They return what's wrong, or an empty text.
	std::string RenameDemoFile(const std::filesystem::path& folder, const std::string& demo, const std::string& name);
	// In a window of Windows.
	std::string OpenFolder(const std::filesystem::path& folder);
	// Whether the player uses the game now, and not another window.
	bool GameInFront();
	// To the recycle bin of Windows.
	std::string DeleteDemoFile(const std::filesystem::path& folder, const std::string& demo);
}
