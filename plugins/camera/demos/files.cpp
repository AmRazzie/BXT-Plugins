#include "files.hpp"

#include <algorithm>
#include <system_error>

#ifdef _WIN32
#include <Windows.h>
#include <shellapi.h>
#endif

#include "saved.hpp"

namespace camera
{
	namespace
	{
		std::filesystem::path FileOf(const std::filesystem::path& folder, const std::string& demo)
		{
			return folder / DemoFileName(demo);
		}

		bool GoodName(const std::string& name)
		{
			return !name.empty() && name.front() != ' ' && name.back() != ' ' && name.find_first_of("/\\:*?<>|;.\"") == std::string::npos
				&& std::all_of(name.begin(), name.end(), [](unsigned char letter) { return letter >= ' ' && letter <= '~'; });
		}
	}

	std::filesystem::path DemoFileName(const std::string& demo)
	{
		// The name can also come from the console, and then it isn't always UTF-8.
		try {
			return std::filesystem::u8path(demo + ".dem");
		} catch (const std::system_error&) {
			return std::filesystem::path(demo + ".dem");
		}
	}

	std::string RenameDemoFile(const std::filesystem::path& folder, const std::string& demo, const std::string& name)
	{
		if (!GoodName(name))
			return "This name can't be used for a file.";
		const auto old = FileOf(folder, demo), renamed = FileOf(folder, demo.substr(0, demo.rfind('/') + 1) + name);
		std::error_code error;
		if (!std::filesystem::is_regular_file(old, error))
			return "The demo isn't there anymore.";
		// Big letters can become small ones, which is the same file on Windows.
		if (std::filesystem::exists(renamed, error) && !std::filesystem::equivalent(old, renamed, error))
			return "There's already a demo with this name.";
		std::filesystem::rename(old, renamed, error);
		return error ? "This demo can't be renamed now. Something else may use it." : "";
	}

	std::string OpenFolder(const std::filesystem::path& folder)
	{
		std::error_code error;
		const auto path = std::filesystem::absolute(folder, error);
		if (error || !std::filesystem::is_directory(path, error))
			return "The folder isn't there.";
#ifdef _WIN32
		auto text = path.wstring();
		std::replace(text.begin(), text.end(), L'/', L'\\');
		// More than 32 means that it worked.
		if (reinterpret_cast<intptr_t>(ShellExecuteW(nullptr, L"open", text.c_str(), nullptr, nullptr, SW_SHOWNORMAL)) <= 32)
			return "Windows couldn't open the folder " + path.u8string() + ".";
#endif
		return "";
	}

	std::string OpenPage(const std::string& address)
	{
#ifdef _WIN32
		if (reinterpret_cast<intptr_t>(ShellExecuteA(nullptr, "open", address.c_str(), nullptr, nullptr, SW_SHOWNORMAL)) <= 32)
			return "Windows couldn't open the page " + address;
#endif
		return "The page is open in your browser: " + address;
	}

	bool GameInFront()
	{
#ifdef _WIN32
		DWORD process = 0;
		GetWindowThreadProcessId(GetForegroundWindow(), &process);
		return process == GetCurrentProcessId();
#else
		return true;
#endif
	}

	bool ToRecycleBin(const std::filesystem::path& path)
	{
		std::error_code error;
		const auto file = std::filesystem::absolute(path, error);
		if (error || !std::filesystem::is_regular_file(file, error))
			return false;
#ifdef _WIN32
		// A list of files, which ends with an empty one.
		auto files = file.wstring();
		std::replace(files.begin(), files.end(), L'/', L'\\');
		files.push_back(L'\0');
		SHFILEOPSTRUCTW operation = {};
		operation.wFunc = FO_DELETE;
		operation.pFrom = files.c_str();
		// Windows can't ask anything while the game has the screen.
		operation.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_NOERRORUI | FOF_SILENT;
		return SHFileOperationW(&operation) == 0 && !operation.fAnyOperationsAborted;
#else
		return std::filesystem::remove(file, error);
#endif
	}

	std::string DeleteDemoFile(const std::filesystem::path& folder, const std::string& demo)
	{
		std::error_code error;
		const auto file = FileOf(folder, demo);
		if (!std::filesystem::is_regular_file(file, error))
			return "The demo isn't there anymore.";
		return ToRecycleBin(file) ? "" : "This demo can't be deleted now. Something else may use it.";
	}
}
