#include "presets.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <sstream>

namespace presets
{
	namespace
	{
		namespace fs = std::filesystem;

		const char EXTENSION[] = ".cfg";
		const char LOAD[] = "bxt_plugins_load", UNLOAD[] = "bxt_plugins_unload";
		// The names in presets from before Bunnymod XT renamed these commands.
		const char OLD_LOAD[] = "bxt_plugin_load", OLD_UNLOAD[] = "bxt_plugin_unload";
		// Comments that start the parts of a file. Only the settings need them, to know which are from plugins.
		const char* const TITLES[] = { "// BXT settings", "// Plugin settings", "// Plugins that are loaded", "// Key binds" };

		char Lower(char letter)
		{
			return static_cast<char>(std::tolower(static_cast<unsigned char>(letter)));
		}

		std::string Lower(std::string text)
		{
			for (auto& letter : text)
				letter = Lower(letter);
			return text;
		}

		// Splits a line like the console does.
		std::vector<std::string> Words(const std::string& line)
		{
			std::vector<std::string> words;
			size_t i = 0;
			while (true) {
				while (i < line.size() && static_cast<unsigned char>(line[i]) <= ' ')
					++i;
				if (i == line.size() || line.compare(i, 2, "//") == 0)
					return words;
				size_t end;
				if (line[i] == '"') {
					end = std::min(line.find('"', ++i), line.size());
					words.push_back(line.substr(i, end - i));
					i = std::min(end + 1, line.size());
				} else {
					end = i;
					while (end < line.size() && static_cast<unsigned char>(line[end]) > ' ')
						++end;
					words.push_back(line.substr(i, end - i));
					i = end;
				}
			}
		}

		// Whether it can be between quotes.
		bool CanQuote(const std::string& text)
		{
			// The console cuts longer words.
			return text.size() < 1000 && std::none_of(text.begin(), text.end(), [](unsigned char letter) {
				return letter < ' ' || letter == '"';
			});
		}

		// A name that is a command of its own, and not several.
		bool ValidSetting(const std::string& name)
		{
			return !name.empty() && name.size() < 64 && std::all_of(name.begin(), name.end(), [](unsigned char letter) {
				return std::isalnum(letter) || letter == '_' || letter == '-' || letter == '.';
			});
		}

		std::string Set(const std::string& name, const std::string& value)
		{
			return name + " \"" + value + "\"";
		}

		std::string Bind(const std::string& key, const std::string& command)
		{
			return "bind \"" + key + "\" \"" + command + "\"";
		}

		// Loading a preset from before the player bound the menu shouldn't take its key.
		bool KeepsBind(const std::string& command)
		{
			return Lower(command).compare(0, 11, "bxt_presets") == 0;
		}

		bool ValidPlugin(const std::string& name)
		{
			return !name.empty() && !SameName(name, "all") && std::all_of(name.begin(), name.end(), [](unsigned char letter) {
				return std::isalnum(letter) || letter == '_' || letter == '-';
			});
		}

		// The engine writes the names of keys like this.
		std::string KeyCase(std::string key)
		{
			for (auto& letter : key)
				letter = key.size() == 1 ? Lower(letter) : static_cast<char>(std::toupper(static_cast<unsigned char>(letter)));
			return key;
		}

		// Returns false if the line isn't something that a preset can have.
		bool ReadLine(const std::vector<std::string>& words, Part settings, Preset& preset)
		{
			if (!std::all_of(words.begin(), words.end(), CanQuote))
				return false;
			const bool bind = SameName(words[0], "bind"), unbind = SameName(words[0], "unbind");
			if (bind || unbind) {
				if (words.size() != (bind ? 3 : 2) || words[1].empty())
					return false;
				preset.parts[BINDS][KeyCase(words[1])] = bind ? words[2] : "";
				return true;
			}
			if (words.size() != 2)
				return false;
			const bool load = SameName(words[0], LOAD) || SameName(words[0], OLD_LOAD);
			if (load || SameName(words[0], UNLOAD) || SameName(words[0], OLD_UNLOAD)) {
				if (!ValidPlugin(words[1]))
					return false;
				preset.parts[PLUGINS][words[1]] = load ? "1" : "0";
				return true;
			}
			if (!ValidSetting(words[0]))
				return false;
			preset.parts[settings][words[0]] = words[1];
			return true;
		}
	}

	bool IgnoreCase::operator()(const std::string& a, const std::string& b) const
	{
		return Lower(a) < Lower(b);
	}

	bool SameName(const std::string& a, const std::string& b)
	{
		return Lower(a) == Lower(b);
	}

	bool Matches(const std::string& name, const std::string& patterns)
	{
		std::istringstream stream(Lower(patterns));
		const auto lower = Lower(name);
		for (std::string pattern; stream >> pattern;) {
			if (pattern.back() == '*' ? lower.compare(0, pattern.size() - 1, pattern, 0, pattern.size() - 1) == 0
				: lower == pattern)
				return true;
		}
		return false;
	}

	unsigned Preset::Included() const
	{
		unsigned included = 0;
		for (int i = 0; i < PART_COUNT; ++i)
			if (!parts[i].empty())
				included |= 1u << i;
		return included;
	}

	const std::string* Preset::FindSetting(const std::string& name) const
	{
		for (const auto part : { BXT_SETTINGS, PLUGIN_SETTINGS }) {
			const auto setting = parts[part].find(name);
			if (setting != parts[part].end())
				return &setting->second;
		}
		return nullptr;
	}

	std::vector<std::string> PluginChanges(const Preset& current, const Preset& preset)
	{
		std::vector<std::string> commands;
		// The ones that were removed from the computer aren't there.
		for (const auto& plugin : current.parts[PLUGINS]) {
			const auto wanted = preset.parts[PLUGINS].find(plugin.first);
			if (wanted != preset.parts[PLUGINS].end() && wanted->second != plugin.second)
				commands.push_back(std::string(wanted->second == "1" ? LOAD : UNLOAD) + ' ' + plugin.first);
		}
		return commands;
	}

	std::vector<std::string> SettingChanges(const Preset& current, const Preset& preset, std::vector<std::string>& missing)
	{
		std::vector<std::string> commands;
		for (const auto part : { BXT_SETTINGS, PLUGIN_SETTINGS }) {
			for (const auto& setting : preset.parts[part]) {
				const auto now = current.FindSetting(setting.first);
				if (!now)
					missing.push_back(setting.first);
				else if (*now != setting.second)
					commands.push_back(Set(setting.first, setting.second));
			}
		}
		for (const auto& bind : preset.parts[BINDS]) {
			const auto found = current.parts[BINDS].find(bind.first);
			const auto now = found != current.parts[BINDS].end() ? found->second : "";
			if (now == bind.second || (KeepsBind(now) && !KeepsBind(bind.second)))
				continue;
			commands.push_back(bind.second.empty() ? "unbind \"" + bind.first + "\"" : Bind(bind.first, bind.second));
		}
		return commands;
	}

	Preset UndoFor(const Preset& current, const Preset& preset)
	{
		Preset undo;
		for (const auto part : { BXT_SETTINGS, PLUGIN_SETTINGS })
			for (const auto& setting : preset.parts[part])
				if (const auto now = current.FindSetting(setting.first))
					undo.parts[part][setting.first] = *now;
		for (const auto& plugin : preset.parts[PLUGINS]) {
			const auto now = current.parts[PLUGINS].find(plugin.first);
			if (now != current.parts[PLUGINS].end())
				undo.parts[PLUGINS].insert(*now);
		}
		// It's only empty if the binds couldn't be read.
		if (current.parts[BINDS].empty())
			return undo;
		for (const auto& bind : preset.parts[BINDS]) {
			const auto now = current.parts[BINDS].find(bind.first);
			undo.parts[BINDS][bind.first] = now != current.parts[BINDS].end() ? now->second : "";
		}
		return undo;
	}

	Files::Files(fs::path folder)
		: folder(std::move(folder))
	{
	}

	bool Files::ValidLetter(char letter)
	{
		return (letter >= 'a' && letter <= 'z') || (letter >= 'A' && letter <= 'Z') || (letter >= '0' && letter <= '9')
			|| letter == ' ' || letter == '-' || letter == '_';
	}

	bool Files::ValidName(const std::string& name)
	{
		if (name.empty() || name.size() > MAX_NAME || name.front() == ' ' || name.back() == ' '
			|| !std::all_of(name.begin(), name.end(), ValidLetter))
			return false;
		// Windows has devices with these names.
		const auto lower = Lower(name);
		if (lower.size() == 4 && (lower.compare(0, 3, "com") == 0 || lower.compare(0, 3, "lpt") == 0) && std::isdigit(static_cast<unsigned char>(lower[3])))
			return false;
		return lower != "con" && lower != "nul" && lower != "aux" && lower != "prn";
	}

	fs::path Files::Path(const std::string& name) const
	{
		return folder / (name + EXTENSION);
	}

	std::vector<std::string> Files::Names() const
	{
		std::vector<std::string> names;
		std::error_code error;
		for (fs::directory_iterator it(folder, error), end; !error && it != end; it.increment(error)) {
			if (Lower(it->path().extension().u8string()) != EXTENSION)
				continue;
			// Other names can't be typed.
			const auto name = it->path().stem().u8string();
			if (ValidName(name))
				names.push_back(name);
		}
		std::sort(names.begin(), names.end(), IgnoreCase());
		return names;
	}

	std::string Files::Find(const std::string& name) const
	{
		for (const auto& other : Names())
			if (SameName(name, other))
				return other;
		return "";
	}

	bool Files::Read(const std::string& name, Preset& preset, std::vector<int>& wrong_lines) const
	{
		std::ifstream file(Path(name));
		if (!file)
			return false;
		Part settings = BXT_SETTINGS;
		int number = 0;
		for (std::string line; std::getline(file, line);) {
			++number;
			// Notepad can put this in front of the text.
			if (number == 1 && line.compare(0, 3, "\xEF\xBB\xBF") == 0)
				line.erase(0, 3);
			for (const auto part : { BXT_SETTINGS, PLUGIN_SETTINGS })
				if (line.compare(0, std::string(TITLES[part]).size(), TITLES[part]) == 0)
					settings = part;
			const auto words = Words(line);
			if (!words.empty() && !ReadLine(words, settings, preset))
				wrong_lines.push_back(number);
		}
		return !file.bad();
	}

	bool Files::Write(const std::string& name, const Preset& preset, std::vector<std::string>& skipped) const
	{
		std::ostringstream text;
		text << "// A preset of the BXT plugin \"presets\". You can edit it here, and delete the lines that it shouldn't change.\n"
			"// Updating the preset in the menu replaces everything in this file.\n";
		for (int part = 0; part < PART_COUNT; ++part) {
			const auto& values = preset.parts[part];
			if (values.empty())
				continue;
			text << '\n' << TITLES[part] << '\n';
			if (part == BINDS)
				text << "// To add one: bind \"KEY\" \"command\". To make a key do nothing: unbind \"KEY\"\n";
			for (const auto& value : values) {
				if (!CanQuote(value.first) || !CanQuote(value.second))
					skipped.push_back(value.first);
				else if (part == BINDS)
					text << (value.second.empty() ? "unbind \"" + value.first + '"' : Bind(value.first, value.second)) << '\n';
				else if (part == PLUGINS)
					text << (value.second == "1" ? LOAD : UNLOAD) << ' ' << value.first << '\n';
				else if (ValidSetting(value.first))
					text << Set(value.first, value.second) << '\n';
				else
					skipped.push_back(value.first);
			}
		}

		std::error_code error;
		fs::create_directories(folder, error);
		// The old file stays if something goes wrong in the middle.
		auto temporary = Path(name);
		temporary += ".tmp";
		std::ofstream file(temporary);
		file << text.str();
		file.close();
		if (file)
			fs::rename(temporary, Path(name), error);
		if (file && !error)
			return true;
		fs::remove(temporary, error);
		return false;
	}

	bool Files::Rename(const std::string& from, const std::string& to) const
	{
		std::error_code error;
		fs::rename(Path(from), Path(to), error);
		return !error;
	}

	bool Files::Delete(const std::string& name) const
	{
		std::error_code error;
		return fs::remove(Path(name), error) && !error;
	}
}
