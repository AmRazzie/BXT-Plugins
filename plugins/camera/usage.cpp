#include "usage.hpp"

#include <algorithm>
#include <cstdlib>
#include <deque>
#include <fstream>
#include <map>
#include <system_error>
#include <tuple>

#include "actions.hpp"
#include "scene.hpp"

namespace camera
{
	namespace usage
	{
		namespace
		{
			// These have no button, command or variable of their own.
			const char* const OTHERS[] = { "Playing a demo from the list", "Playing a folder from the list", "Renaming a demo", "Deleting a demo",
				"Moving in a demo with the timeline", "Saving a preset of pinned menus", "Loading a preset of pinned menus",
				"Removing a preset of pinned menus", "Keeping the pointer with a right click" };
			const char* const UNKNOWN = "the console, a bind, a config file or another plugin";
			constexpr size_t MOST_CHANGES = 300;

			struct Variable
			{
				bxt_cvar* cvar;
				std::string name, normal, value;
			};

			struct Change
			{
				bxt_cvar* cvar;
				std::string date, name, from, to, by;

				std::string Text() const
				{
					return date + "  " + name + "  \"" + from + "\" -> \"" + to + "\"  by " + by;
				}
			};

			bxt_cvar* on = nullptr;
			std::vector<Variable> variables;
			std::vector<Command> all_commands;
			// The kind, the name, and how it was used.
			using Counts = std::map<std::tuple<std::string, std::string, std::string>, long>;
			Counts counts;
			std::string since;
			int starts = 0;
			std::deque<std::string> old_changes; // From the file.
			std::deque<Change> changes;
			double last_change = -100;
			bool was_on = false, read = false, unsaved = false;
			double saved_at = 0;
			int doing = 0;

			// Tabs are between the parts of a line.
			std::string OneLine(std::string text)
			{
				for (auto& letter : text)
					if (static_cast<unsigned char>(letter) < ' ')
						letter = ' ';
				return text;
			}

			void Add(const std::string& kind, const std::string& name, const std::string& how)
			{
				if (!On() || name.empty())
					return;
				++counts[{ kind, name, how }];
				unsaved = true;
			}

			std::filesystem::path DataFile()
			{
				return plugin_folder / "usage-data.txt";
			}

			void Read()
			{
				if (std::exchange(read, true))
					return;
				std::ifstream file(DataFile());
				for (std::string line; std::getline(file, line);) {
					if (!line.empty() && line.back() == '\r')
						line.pop_back();
					std::vector<std::string> parts(1);
					for (const char letter : line)
						if (letter == '\t')
							parts.emplace_back();
						else
							parts.back() += letter;
					if (parts.size() == 2 && parts[0] == "since")
						since = parts[1];
					else if (parts.size() == 2 && parts[0] == "starts")
						starts = std::atoi(parts[1].c_str());
					else if (parts.size() == 2 && parts[0] == "change")
						old_changes.push_back(parts[1]);
					else if (parts.size() == 4)
						counts[{ parts[0], parts[1], parts[2] }] += std::atol(parts[3].c_str());
				}
				if (since.empty())
					since = DateText();
				++starts;
				unsaved = true;
			}

			// First to another file, so that nothing gets lost if this fails.
			void Save()
			{
				if (!read || !unsaved)
					return;
				unsaved = false;
				saved_at = Now();
				auto unfinished = DataFile();
				unfinished += ".new";
				{
					std::ofstream file(unfinished);
					file << "since\t" << since << "\nstarts\t" << starts << '\n';
					for (const auto& count : counts)
						file << std::get<0>(count.first) << '\t' << std::get<1>(count.first) << '\t' << std::get<2>(count.first) << '\t' << count.second << '\n';
					for (const auto& change : old_changes)
						file << "change\t" << change << '\n';
					for (const auto& change : changes)
						file << "change\t" << change.Text() << '\n';
					file.close();
					if (!file)
						return;
				}
				std::error_code error;
				std::filesystem::rename(unfinished, DataFile(), error);
			}

			void Changed(Variable& variable, const std::string& value, const std::string& by)
			{
				constexpr double SAME_CHANGE = 1;
				const bool same = by == DRAGGING && !changes.empty() && changes.back().cvar == variable.cvar && changes.back().by == by && Now() - last_change < SAME_CHANGE;
				last_change = Now();
				if (same) {
					changes.back().to = OneLine(value);
				} else {
					changes.push_back({ variable.cvar, DateText(), variable.name, OneLine(variable.value), OneLine(value), by });
					if (old_changes.size() + changes.size() > MOST_CHANGES)
						old_changes.empty() ? changes.pop_front() : old_changes.pop_front();
					Add("setting", variable.name, by);
				}
				variable.value = value;
				unsaved = true;
			}

			// Finds what changed since the last time.
			void Compare(const std::string& by)
			{
				for (auto& variable : variables) {
					const auto value = Text(variable.cvar);
					if (value != variable.value)
						Changed(variable, value, by);
				}
			}

			void BXT_CALL Run(bxt_plugin* self, int argc, const char* const* argv, void* user)
			{
				const auto& command = *static_cast<const Command*>(user);
				const auto client = game->Client();
				Add("command", command.name, client && client->Con_IsVisible && client->Con_IsVisible() ? "console" : "bind or config file");
				const Doing by(command.name);
				command.function(self, argc, argv, nullptr);
			}

			std::vector<std::string> Buttons()
			{
				std::vector<std::string> names;
				for (const auto& all : ACTIONS)
					for (const auto& info : all) {
						const auto name = ActionText(info.action);
						// These two are part of using the menu at all.
						if (info.action != MenuAction::CLOSE && info.action != MenuAction::SETTINGS && std::find(names.begin(), names.end(), name) == names.end())
							names.push_back(name);
					}
				return names;
			}

			std::string Section(const std::string& title, const std::string& kind, const std::vector<std::string>& names, const char* never)
			{
				struct Used
				{
					std::string name, how;
					long count = 0;
				};
				std::vector<Used> used;
				std::string unused;
				for (const auto& name : names) {
					Used one{ name, "" };
					for (const auto& count : counts) {
						if (std::get<0>(count.first) != kind || std::get<1>(count.first) != name)
							continue;
						one.count += count.second;
						one.how += (one.how.empty() ? "" : ", ") + std::get<2>(count.first) + ": " + std::to_string(count.second);
					}
					if (one.count)
						used.push_back(one);
					else
						unused += "         " + name + '\n';
				}
				std::stable_sort(used.begin(), used.end(), [](const Used& a, const Used& b) { return a.count > b.count; });
				std::string text = "\n=== " + title + " ===\n" + std::to_string(used.size()) + " of " + std::to_string(names.size()) + " were used.\n\n";
				for (const auto& one : used) {
					const auto number = std::to_string(one.count);
					text += std::string(number.size() < 7 ? 7 - number.size() : 0, ' ') + number + "  " + one.name + (one.how.empty() ? "" : "  (" + one.how + ")") + '\n';
				}
				return text + (unused.empty() ? "" : std::string("\n") + never + '\n' + unused);
			}

			void BXT_CALL ReportCommand(bxt_plugin*, int, const char* const*, void*)
			{
				Read();
				if (On() && was_on)
					Compare(UNKNOWN);
				Save();
				std::vector<std::string> commands, settings, others(std::begin(OTHERS), std::end(OTHERS));
				for (const auto& command : all_commands)
					commands.push_back(command.name);
				std::string different;
				for (const auto& variable : variables) {
					settings.push_back(variable.name);
					const auto value = Text(variable.cvar);
					if (value != variable.normal)
						different += "         " + variable.name + " \"" + value + "\", normally \"" + variable.normal + "\"\n";
				}
				const auto path = plugin_folder / "usage.txt";
				std::ofstream file(path);
				file << "What was used of the camera plugin, written " << DateText() << "\nCounted since " << since << ", in " << starts
					<< (starts == 1 ? " start" : " starts") << " of the plugin with bxt_camera_usage 1.\n"
					<< Section("Buttons and their keys", "button", Buttons(), "Never used:")
					<< Section("Commands", "command", commands, "Never used:")
					<< "\n(\"menu\" means that something in the menu used this command.)\n"
					<< Section("Settings", "setting", settings, "Never changed:")
					<< "\nNot at their normal value now, also if they were changed while nothing was counted:\n" << (different.empty() ? "         None\n" : different)
					<< Section("Other features", "other", others, "Never used:")
					<< "\n=== The last changes of settings ===\n\n";
				for (const auto& change : old_changes)
					file << change << '\n';
				for (const auto& change : changes)
					file << change.Text() << '\n';
				file.close();
				Print(file ? "Wrote what was used to " + path.u8string() + (On() ? "" : "\nNothing is counted now, bxt_camera_usage 1 starts it.")
					: "This file couldn't be written: " + path.u8string());
			}

			void BXT_CALL ResetCommand(bxt_plugin*, int, const char* const*, void*)
			{
				Read();
				counts.clear();
				old_changes.clear();
				changes.clear();
				since = DateText();
				starts = 1;
				unsaved = true;
				Save();
				Print("The counts start again at 0.");
			}
		}

		bool On()
		{
			return on && Enabled(on);
		}

		void AddVariable(bxt_cvar* cvar, const char* name, const char* value)
		{
			variables.push_back({ cvar, name, value, value });
		}

		bool AddCommands(const std::vector<Command>& commands)
		{
			on = api->cvar(plugin, "bxt_camera_usage", "0");
			if (!on || !api->command(plugin, "bxt_camera_usage_report", ReportCommand, nullptr)
				|| !api->command(plugin, "bxt_camera_usage_reset", ResetCommand, nullptr))
				return false;
			// The pointers to them have to stay the same.
			all_commands = commands;
			for (auto& command : all_commands)
				if (!api->command(plugin, command.name, Run, &command))
					return false;
			return true;
		}

		void Button(MenuAction action, const std::string& how)
		{
			Add("button", ActionText(action), how);
		}

		void FromMenu(bxt_command_fn function)
		{
			if (!On())
				return;
			for (const auto& command : all_commands)
				if (command.function == function)
					Add("command", command.name, "menu");
		}

		void Other(const std::string& name)
		{
			Add("other", name, "menu");
		}

		void Accept(bxt_cvar* cvar)
		{
			if (!On())
				return;
			for (auto& variable : variables)
				if (variable.cvar == cvar)
					variable.value = Text(cvar);
		}

		Doing::Doing(std::string what)
			: what(std::move(what)), on(On() && was_on)
		{
			// Something can be inside of another one, and then the outer one did it.
			if (on && doing++ == 0)
				Compare(UNKNOWN);
		}

		Doing::~Doing()
		{
			if (on && --doing == 0 && On())
				Compare(what);
		}

		void Frame()
		{
			if (!On()) {
				if (std::exchange(was_on, false))
					Save();
				return;
			}
			if (!std::exchange(was_on, true)) {
				Read();
				for (auto& variable : variables)
					variable.value = Text(variable.cvar);
			}
			Compare(UNKNOWN);
			constexpr double SAVE_SECONDS = 30;
			if (unsaved && Now() - saved_at > SAVE_SECONDS)
				Save();
		}

		void Unload()
		{
			Save();
		}
	}
}
