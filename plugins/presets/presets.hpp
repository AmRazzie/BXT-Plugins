#pragma once

#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace presets
{
	// The console doesn't care about the case of names.
	struct IgnoreCase
	{
		bool operator()(const std::string& a, const std::string& b) const;
	};
	using Values = std::map<std::string, std::string, IgnoreCase>;

	bool SameName(const std::string& a, const std::string& b);
	// Patterns are separated with spaces, and * at the end matches everything that starts the same way.
	bool Matches(const std::string& name, const std::string& patterns);

	// What a preset can include.
	enum Part { BXT_SETTINGS, PLUGIN_SETTINGS, PLUGINS, BINDS, PART_COUNT };
	constexpr unsigned ALL_PARTS = (1u << PART_COUNT) - 1;

	struct Preset
	{
		// From the names of variables to their values, from the names of plugins to "1" if they are loaded or "0", and
		// from the names of keys to their commands. An empty command unbinds the key.
		Values parts[PART_COUNT];

		// A bit for each part that isn't empty.
		unsigned Included() const;
		const std::string* FindSetting(const std::string& name) const;
	};

	// The console commands that change something in the preset. The rest of the game's settings stay the same. Variables
	// can only be compared after the plugins are loaded.
	std::vector<std::string> PluginChanges(const Preset& current, const Preset& preset);
	// Variables that aren't in the game are added to missing.
	std::vector<std::string> SettingChanges(const Preset& current, const Preset& preset, std::vector<std::string>& missing);
	// What brings back the current state after loading the preset.
	Preset UndoFor(const Preset& current, const Preset& preset);

	// The presets are config files in one folder, which players can also edit.
	class Files
	{
	public:
		explicit Files(std::filesystem::path folder);

		static constexpr size_t MAX_NAME = 32;
		static bool ValidLetter(char letter);
		static bool ValidName(const std::string& name);

		std::vector<std::string> Names() const;
		// The name with the case that the file has, or an empty string if there's no such preset.
		std::string Find(const std::string& name) const;
		// Adds the numbers of lines that it doesn't understand to wrong_lines.
		bool Read(const std::string& name, Preset& preset, std::vector<int>& wrong_lines) const;
		// Returns false if the file couldn't be written. Values that can't be in a config file are
		// left out, and their names are added to skipped.
		bool Write(const std::string& name, const Preset& preset, std::vector<std::string>& skipped) const;
		bool Rename(const std::string& from, const std::string& to) const;
		bool Delete(const std::string& name) const;

		const std::filesystem::path& Folder() const { return folder; }

	private:
		std::filesystem::path Path(const std::string& name) const;

		const std::filesystem::path folder;
	};
}
