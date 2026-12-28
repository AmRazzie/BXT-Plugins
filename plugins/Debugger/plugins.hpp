#pragma once

// Looks at the files of the other plugins, without running them.

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace debugger
{
	// What a DLL file says about itself.
	struct Library
	{
		bool readable = false; // Whether it's a DLL at all.
		bool is_32_bit = false;
		bool has_main = false; // Whether it exports bxt_plugin_main.
		std::vector<std::string> needs; // The file names of the libraries it can't run without.
	};
	Library ReadLibrary(const std::filesystem::path& file);

	class PluginFolder
	{
	public:
		explicit PluginFolder(std::filesystem::path folder) : folder(std::move(folder)) {}

		const std::filesystem::path& Path() const { return folder; }
		// The names of the folders with plugins, in the order in which they are loaded.
		std::vector<std::string> Names() const;
		bool Exists(const std::string& plugin) const;
		// From plugin.json, or empty.
		std::string Author(const std::string& plugin) const;
		// A line of a script without the spaces around it, or empty.
		std::string SourceLine(const std::string& plugin, const std::string& file, int line) const;
		// The libraries that the plugin's DLL needs and that aren't on this computer.
		std::vector<std::string> MissingLibraries(const std::string& plugin) const;
		Library PluginLibrary(const std::string& plugin) const;
		// The plugin that has this command or variable in its files, or empty.
		std::string FindName(const std::string& name) const;
		// The name of the plugin that looks the most like this one, or empty.
		std::string Similar(const std::string& plugin) const;

	private:
		std::filesystem::path folder;
	};

	std::string Lower(std::string text);
	bool ReadWhole(const std::filesystem::path& file, std::string& contents);
}
