#include "presets.hpp"

#include <algorithm>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <system_error>

#include "saved.hpp"

namespace camera
{
	PinPresets::PinPresets(std::filesystem::path path)
		: path(std::move(path))
	{
	}

	std::vector<std::pair<std::string, PinPresets::Values>> PinPresets::All() const
	{
		std::vector<std::pair<std::string, Values>> all;
		std::ifstream file(path);
		for (std::string line; std::getline(file, line);) {
			if (!line.empty() && line.back() == '\r')
				line.pop_back();
			if (line.size() > 2 && line.front() == '[' && line.back() == ']') {
				all.push_back({ line.substr(1, line.size() - 2), {} });
				continue;
			}
			std::istringstream stream(line);
			std::string name, value;
			if (!all.empty() && line.rfind("//", 0) != 0 && stream >> name >> std::quoted(value))
				all.back().second[name] = value;
		}
		return all;
	}

	bool PinPresets::Save(const std::string& name, const Values& values) const
	{
		auto all = All();
		const auto found = std::find_if(all.begin(), all.end(), [&](const auto& preset) { return SameName(preset.first, name); });
		if (found == all.end())
			all.push_back({ name, values });
		else
			found->second = values;
		return Write(all);
	}

	bool PinPresets::Remove(const std::string& name) const
	{
		auto all = All();
		all.erase(std::remove_if(all.begin(), all.end(), [&](const auto& preset) { return SameName(preset.first, name); }), all.end());
		return Write(all);
	}

	// First to another file, so that nothing gets lost if this fails.
	bool PinPresets::Write(const std::vector<std::pair<std::string, Values>>& all) const
	{
		auto unfinished = path;
		unfinished += ".new";
		{
			std::ofstream file(unfinished);
			file << "// Presets of pinned menus, saved in the options of the camera menu.\n";
			for (const auto& preset : all) {
				file << "\n[" << preset.first << "]\n";
				for (const auto& value : preset.second)
					file << value.first << ' ' << std::quoted(value.second) << '\n';
			}
			file.close();
			if (!file)
				return false;
		}
		std::error_code error;
		std::filesystem::rename(unfinished, path, error);
		return !error;
	}
}
