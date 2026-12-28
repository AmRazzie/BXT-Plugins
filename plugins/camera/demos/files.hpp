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
	// In the browser of the player.
	std::string OpenPage(const std::string& address);
	// Whether the player uses the game now, and not another window.
	bool GameInFront();
	// With the folders of the demo.
	std::filesystem::path DemoFileName(const std::string& demo);
	// To the recycle bin of Windows. Returns false if that's not possible.
	bool ToRecycleBin(const std::filesystem::path& file);
	// The same for a demo.
	std::string DeleteDemoFile(const std::filesystem::path& folder, const std::string& demo);
}
