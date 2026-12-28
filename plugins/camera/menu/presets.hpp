// Presets of what is pinned, in a file that can also be edited or shared.
#pragma once

#include <filesystem>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace camera
{
	class PinPresets
	{
	public:
		// The names of variables and their values.
		using Values = std::map<std::string, std::string>;

		explicit PinPresets(std::filesystem::path path);

		const std::filesystem::path& Path() const { return path; }
		std::vector<std::pair<std::string, Values>> All() const;
		// Replaces the one with this name. These return false if the file couldn't be written.
		bool Save(const std::string& name, const Values& values) const;
		bool Remove(const std::string& name) const;

	private:
		bool Write(const std::vector<std::pair<std::string, Values>>& all) const;

		const std::filesystem::path path;
	};
}
