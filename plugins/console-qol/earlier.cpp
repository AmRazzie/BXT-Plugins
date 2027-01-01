#include "earlier.hpp"

#include <fstream>

#include "filters.hpp"

namespace console
{
	void EarlierLines::Start(const std::vector<std::filesystem::path>& where)
	{
		folders = where;
		before = Files();
	}

	std::set<std::filesystem::path> EarlierLines::Files() const
	{
		std::set<std::filesystem::path> files;
		for (const auto& folder : folders) {
			std::error_code error;
			for (std::filesystem::directory_iterator it(folder, error), end; !error && it != end; it.increment(error)) {
				const auto name = it->path().filename().u8string();
				const std::string text(name.begin(), name.end());
				if (text.size() == 14 && Matches(text.substr(0, 7), COMMAND) && Matches(text.substr(10), ".txt"))
					files.insert(it->path());
			}
		}
		return files;
	}

	bool EarlierLines::Read(std::vector<std::string>& lines)
	{
		for (const auto& path : Files()) {
			if (before.count(path))
				continue;
			{
				std::ifstream file(path);
				if (!file)
					return false;
				for (std::string line; std::getline(file, line);) {
					while (!line.empty() && (line.back() == '\r' || line.back() == '\0'))
						line.pop_back();
					lines.push_back(line);
				}
			}
			std::error_code error;
			std::filesystem::remove(path, error);
			return true;
		}
		return false;
	}
}
