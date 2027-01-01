#include "presets.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <system_error>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <dlfcn.h>
#endif

#include "filter.hpp"
#include "menu.hpp"

namespace hli::presets
{
	namespace
	{
		// Everything that the player sees in the level. What isn't here stays as it is, such as the look of the menu.
		const struct { const char* name; bxt_cvar*& cvar; } VARIABLES[] = {
			{ "hli_npc_track_all", cvars.track_all },
			{ "hli_npc_track_types", cvars.types },
			{ "hli_npc_track_excluded", cvars.excluded },
			{ "hli_npc_text", cvars.text },
			{ "hli_npc_dead", cvars.dead },
			{ "hli_npc_spawnflags", cvars.spawnflags },
			{ "hli_squads", cvars.squads },
			{ "hli_nodes", cvars.nodes },
			{ "hli_node_links", cvars.node_links },
			{ "hli_cine", cvars.cine },
			{ "hli_cine_possess", cvars.cine_possess },
			{ "hli_routes", cvars.routes },
			{ "hli_bbox", cvars.bbox },
			{ "hli_sounds", cvars.sounds },
			{ "hli_sound_range", cvars.sound_range },
			{ "hli_sound_links", cvars.sound_links },
			{ "hli_bigmomma", cvars.bigmomma },
		};
		const char RADIUS[] = "radius_of_all"; // This one has no variable.

		std::vector<Preset> all;
		std::string loaded; // Names.
		std::string entered; // The map where the player is.
		std::string entered_with; // The preset that is for it.

		std::filesystem::path Path()
		{
			static const auto path = [] {
				#ifdef _WIN32
				HMODULE module = nullptr;
				GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&all), &module);
				std::wstring file(32768, L'\0');
				file.resize(GetModuleFileNameW(module, &file[0], static_cast<DWORD>(file.size())));
				return std::filesystem::path(file).parent_path() / "presets.txt";
				#else
				Dl_info info = {};
				dladdr(&all, &info);
				return std::filesystem::absolute(info.dli_fname ? info.dli_fname : "").parent_path() / "presets.txt";
				#endif
			}();
			return path;
		}

		Preset* FindOwn(const std::string& name)
		{
			const auto found = std::find_if(all.begin(), all.end(), [&](const auto& preset) { return SameName(preset.name, name); });
			return found == all.end() ? nullptr : &*found;
		}

		// Another game could have changed the file, so it's read again before every change. False if it's there but can't be read,
		// because writing it would then lose everything.
		bool ReadFile()
		{
			std::error_code error;
			const auto status = std::filesystem::status(Path(), error);
			if (status.type() == std::filesystem::file_type::not_found) {
				all.clear();
				return true;
			}
			std::ifstream file(Path());
			if (!file)
				return false;
			std::vector<Preset> read;
			for (std::string line; std::getline(file, line);) {
				if (!line.empty() && line.back() == '\r')
					line.pop_back();
				if (line.size() > 2 && line.front() == '[' && line.back() == ']') {
					read.push_back({ line.substr(1, line.size() - 2) });
					continue;
				}
				std::istringstream stream(line);
				std::string key;
				if (read.empty() || line.rfind("//", 0) == 0 || !(stream >> key))
					continue;
				auto& preset = read.back();
				if (key == "monster") {
					track::Record monster;
					std::string choice;
					stream >> choice >> std::quoted(monster.name) >> std::quoted(monster.classname) >> std::quoted(monster.targetname)
						>> std::quoted(monster.globalname) >> std::quoted(monster.model) >> monster.body >> monster.skin;
					monster.choice = choice == "tracked" ? Choice::TRACKED : choice == "hidden" ? Choice::HIDDEN : Choice::NONE;
					preset.monsters.push_back(monster);
				} else if (key == "place") {
					std::string map;
					track::Record::Sample sample;
					if (!preset.monsters.empty() && stream >> std::quoted(map) >> sample.origin.x >> sample.origin.y >> sample.origin.z >> sample.from) {
						if (!(stream >> sample.until))
							sample.until = sample.from;
						preset.monsters.back().samples[map].push_back(sample);
					}
				} else if (key == "number") {
					std::string map;
					track::Record::Number number;
					if (!preset.monsters.empty() && stream >> std::quoted(map) >> number.number >> number.place >> number.count)
						preset.monsters.back().numbers[map].push_back(number);
				} else {
					std::string value;
					if (!(stream >> std::quoted(value)))
						continue;
					if (key == "map")
						preset.map = value;
					else
						preset.values[key] = value;
				}
			}
			if (file.bad())
				return false;
			all = read;
			return true;
		}

		// First to another file, so that nothing gets lost if this fails.
		bool WriteFile()
		{
			auto unfinished = Path();
			unfinished += ".new";
			{
				std::ofstream file(unfinished);
				file << "// Presets of hlinspect, saved with its menu or with hli_preset_save.\n" << std::setprecision(8);
				for (const auto& preset : all) {
					file << "\n[" << preset.name << "]\nmap " << std::quoted(preset.map) << '\n';
					for (const auto& value : preset.values)
						file << value.first << ' ' << std::quoted(value.second) << '\n';
					for (const auto& monster : preset.monsters) {
						file << "monster " << (monster.choice == Choice::TRACKED ? "tracked" : monster.choice == Choice::HIDDEN ? "hidden" : "named") << ' '
							<< std::quoted(monster.name) << ' ' << std::quoted(monster.classname) << ' ' << std::quoted(monster.targetname) << ' '
							<< std::quoted(monster.globalname) << ' ' << std::quoted(monster.model) << ' ' << monster.body << ' ' << monster.skin << '\n';
						for (const auto& map : monster.numbers)
							for (const auto& number : map.second)
								file << "number " << std::quoted(map.first) << ' ' << number.number << ' ' << number.place << ' ' << number.count << '\n';
						for (const auto& map : monster.samples)
							for (const auto& sample : map.second)
								file << "place " << std::quoted(map.first) << ' ' << sample.origin.x << ' ' << sample.origin.y << ' ' << sample.origin.z << ' '
									<< sample.from << ' ' << sample.until << '\n';
					}
				}
				file.close();
				if (!file)
					return false;
			}
			std::error_code error;
			std::filesystem::rename(unfinished, Path(), error);
			return !error;
		}

		// Returns what the change tells, or why it isn't saved.
		template<typename Change>
		std::string Edit(const Change& change)
		{
			if (!ReadFile())
				return "presets.txt in the folder of hlinspect can't be read, so nothing was changed.";
			const auto before = all;
			const auto text = change();
			if (WriteFile())
				return text;
			all = before;
			return "presets.txt in the folder of hlinspect can't be written, so nothing was saved.";
		}

		std::string NoPreset(const std::string& name)
		{
			return "There's no preset \"" + name + "\".";
		}

		bool Writable(const std::string& text)
		{
			return std::none_of(text.begin(), text.end(), [](unsigned char letter) { return std::iscntrl(letter); });
		}

		bool ValidName(const std::string& name)
		{
			return name.find_first_not_of(' ') != std::string::npos && Writable(name);
		}

		const Preset* ExactlyFor(const std::string& map)
		{
			const auto found = std::find_if(all.begin(), all.end(), [&](const auto& preset) {
				const auto maps = filter::Maps(preset.map);
				return std::any_of(maps.begin(), maps.end(), [&](const auto& one) { return SameName(one, map); });
			});
			return found == all.end() ? nullptr : &*found;
		}

		// The name of the map itself wins, and then the longest text with *.
		const Preset* BestFor(const std::string& map)
		{
			const Preset* best = ExactlyFor(map);
			if (best)
				return best;
			size_t longest = 0;
			for (const auto& preset : all)
				for (const auto& one : filter::Maps(preset.map))
					if (one.size() > longest && filter::Matches(one, map)) {
						longest = one.size();
						best = &preset;
					}
			return best;
		}

		void Apply(const Preset& preset, bool entering)
		{
			for (const auto& variable : VARIABLES) {
				const auto value = preset.values.find(variable.name);
				if (value != preset.values.end())
					Set(variable.cvar, value->second);
			}
			const auto radius = preset.values.find(RADIUS);
			if (radius != preset.values.end())
				ShowAllRadius(radius->second == "1");
			if (!InDemo())
				track::Replace(preset.monsters, entering);
			loaded = preset.name;
		}
	}

	void Read()
	{
		if (!ReadFile())
			Print("hlinspect can't read presets.txt in its folder.");
	}

	const std::vector<Preset>& All()
	{
		return all;
	}

	const Preset* Find(const std::string& name)
	{
		return FindOwn(name);
	}

	bool IsLoaded(const Preset& preset)
	{
		return SameName(preset.name, loaded);
	}

	bool IsFor(const Preset& preset, const std::string& map)
	{
		return !preset.map.empty() && !map.empty() && filter::MatchesMap(preset.map, map);
	}

	std::string CurrentMap()
	{
		return InDemo() || game::Player() ? Map() : "";
	}

	std::vector<std::pair<std::string, std::string>> Describe(const Preset& preset)
	{
		const auto value = [&](const char* name) {
			const auto found = preset.values.find(name);
			return found == preset.values.end() ? std::string() : found->second;
		};
		const auto on = [&](const char* name) { return std::atof(value(name).c_str()) != 0; };
		const auto count = [&](Choice choice) {
			return std::to_string(std::count_if(preset.monsters.begin(), preset.monsters.end(), [&](const auto& monster) { return monster.choice == choice; }));
		};
		const auto list = [&](const char* name) {
			auto names = value(name);
			for (size_t at = 0; (at = names.find('|', at)) != std::string::npos;)
				names.replace(at, 1, ", ");
			return names.empty() ? std::string("none") : names;
		};
		const bool track_all = on("hli_npc_track_all");
		std::vector<std::pair<std::string, std::string>> facts = {
			{ "Tracks all", track_all ? "yes" : "no" },
			{ "Single monsters", count(Choice::TRACKED) },
			{ "Hidden monsters", count(Choice::HIDDEN) },
			{ "Types", list("hli_npc_track_types") },
		};
		if (track_all)
			facts.push_back({ "Hidden types", list("hli_npc_track_excluded") });
		std::string shown;
		const struct { const char* variable; const char* name; } SHOWN[] = {
			{ "hli_npc_text", "text" }, { "hli_npc_spawnflags", "spawn flags" }, { "hli_squads", "squads" }, { "hli_routes", "routes" }, { "hli_bbox", "boxes" },
			{ "hli_sounds", "sounds" }, { "hli_sound_range", "sound range" }, { "hli_sound_links", "sound lines" }, { "hli_cine", "sequences" },
			{ "hli_nodes", "nodes" }, { "hli_bigmomma", "Gonarch's nodes" },
		};
		for (const auto& one : SHOWN)
			if (on(one.variable))
				shown += (shown.empty() ? "" : ", ") + std::string(one.name);
		facts.push_back({ "Shows", shown.empty() ? "nothing" : shown });
		return facts;
	}

	std::string Save(const std::string& name)
	{
		if (!ValidName(name))
			return "The preset needs a name.";
		return Edit([&] {
			auto preset = FindOwn(name);
			if (!preset) {
				const auto map = CurrentMap();
				// The one for all other maps doesn't count.
				const auto taken = BestFor(map);
				all.push_back({ name, taken && !SameName(taken->map, "*") ? "" : map });
				preset = &all.back();
			}
			for (const auto& variable : VARIABLES)
				preset->values[variable.name] = Text(variable.cvar);
			preset->values[RADIUS] = AllRadius() ? "1" : "0";
			// A demo has its own monsters, which can't be found in the game.
			if (!InDemo())
				preset->monsters = track::Copy(preset->map);
			loaded = preset->name;
			return "Saved the preset \"" + preset->name + "\"" + (preset->map.empty() ? "." : ". It loads by itself on " + preset->map + ".");
		});
	}

	std::string Load(const std::string& name)
	{
		Learn();
		const auto preset = Find(name);
		if (!preset)
			return NoPreset(name);
		Apply(*preset, false);
		return "Loaded the preset \"" + preset->name + "\"." + (InDemo() && !preset->monsters.empty() ? " Its single monsters are only for the game, not for demos." : "");
	}

	std::string Delete(const std::string& name)
	{
		return Edit([&] {
			const auto preset = FindOwn(name);
			if (!preset)
				return NoPreset(name);
			const auto text = "Deleted the preset \"" + preset->name + "\".";
			all.erase(all.begin() + (preset - all.data()));
			return text;
		});
	}

	std::string Rename(const std::string& name, const std::string& new_name)
	{
		if (!ValidName(new_name))
			return "The preset needs a name.";
		return Edit([&] {
			const auto preset = FindOwn(name), other = FindOwn(new_name);
			if (!preset)
				return NoPreset(name);
			if (other && other != preset)
				return "There's already a preset \"" + other->name + "\".";
			for (auto known : { &loaded, &entered_with })
				if (SameName(*known, name))
					*known = new_name;
			preset->name = new_name;
			return "The preset is now \"" + new_name + "\".";
		});
	}

	std::string SetMaps(const std::string& name, const std::string& typed)
	{
		if (!Writable(typed))
			return "These can't be the names of maps.";
		const auto join = [](const std::vector<std::string>& maps) {
			std::string text;
			for (const auto& one : maps)
				text += (text.empty() ? "" : "/") + one;
			return text;
		};
		auto text = typed;
		text.erase(std::remove(text.begin(), text.end(), ' '), text.end());
		const auto maps = filter::Maps(text);
		const auto map = join(maps);
		return Edit([&] {
			const auto preset = FindOwn(name);
			if (!preset)
				return NoPreset(name);
			std::string text = map.empty() ? "\"" + preset->name + "\" only loads when you choose it." : "\"" + preset->name + "\" loads by itself on " + map + ".";
			for (auto& other : all)
				if (&other != preset) {
					auto left = filter::Maps(other.map);
					const auto count = left.size();
					left.erase(std::remove_if(left.begin(), left.end(), [&](const auto& one) {
						return std::any_of(maps.begin(), maps.end(), [&](const auto& taken) { return SameName(one, taken); });
					}), left.end());
					if (left.size() == count)
						continue;
					other.map = join(left);
					text += " \"" + other.name + (left.empty() ? "\" doesn't anymore." : "\" is now only for " + other.map + ".");
				}
			preset->map = map;
			return text;
		});
	}

	void Learn()
	{
		const auto known = Find(loaded);
		const auto news = known ? track::News(known->map) : std::vector<track::Record>();
		if (news.empty())
			return;
		// The player didn't ask for this, so there are no messages.
		Edit([&] {
			const auto preset = FindOwn(loaded);
			for (const auto& record : news) {
				if (!preset || record.in_preset >= static_cast<int>(preset->monsters.size()))
					continue;
				auto& monster = preset->monsters[record.in_preset];
				// Another game could have saved other monsters.
				if (monster.classname == record.classname && monster.targetname == record.targetname && monster.model == record.model)
					for (const auto& map : record.samples) {
						monster.samples[map.first] = map.second;
						const auto numbers = record.numbers.find(map.first);
						if (numbers != record.numbers.end())
							monster.numbers[map.first] = numbers->second;
					}
			}
			return std::string();
		});
	}

	void Update()
	{
		if (!game::Player())
			return;
		// The game could also end without telling.
		constexpr double LEARN_SECONDS = 60;
		static double learned = Now();
		if (Now() - learned > LEARN_SECONDS) {
			learned = Now();
			Learn();
		}
		const auto map = Map();
		if (map.empty() || map == entered)
			return;
		entered = map;
		const auto last = entered_with;
		entered_with.clear();
		if (!On(cvars.preset_auto))
			return;
		const auto preset = BestFor(map);
		if (!preset)
			return;
		entered_with = preset->name;
		// With a preset for several maps, what the player changed since the last one stays.
		if (SameName(last, preset->name) && IsLoaded(*preset))
			return;
		Apply(*preset, true);
		const auto text = "Loaded the preset \"" + preset->name + "\" for " + map + ".";
		Print("hlinspect: " + text);
		if (menu.IsOpen())
			menu.Tell(text);
	}
}
