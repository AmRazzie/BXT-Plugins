// From HLInspect, licensed under the GNU GPL version 3. See LICENSE.txt.

#include <algorithm>
#include <cctype>
#include <iterator>

#include "demo.hpp"
#include "filter.hpp"
#include "input.hpp"
#include "known.hpp"
#include "presets.hpp"
#include "show.hpp"
#include "track.hpp"

namespace hli
{
	namespace
	{
		using Args = std::vector<std::string>;

		std::string Join(const Args& args, size_t first = 0)
		{
			std::string text;
			for (size_t i = first; i < args.size(); ++i)
				text += (i > first ? " " : "") + args[i];
			return text;
		}

		std::string NumberAndText(const KnownMonster& monster)
		{
			return std::to_string(monster.index) + ": " + monster.text;
		}

		// Returns whether a demo without data is playing, and says so.
		bool NoData()
		{
			if (!InDemo() || demo::HasData())
				return false;
			Print(NO_DATA);
			return true;
		}

		void TrackAimed(const std::string* name)
		{
			if (NoData())
				return;
			if (InDemo()) {
				show::TrackMiddle(name);
				return;
			}
			const auto entity = game::Aimed();
			if (!entity || !track::Choose(*entity, Choice::TRACKED)) {
				Print("Aim at a monster.");
				return;
			}
			if (name)
				track::Rename(*entity, *name);
			if (const auto record = track::Find(*entity))
				Print("Tracking " + std::to_string(entity->index) + ": " + track::Label(*record));
		}

		// By its number, or by its text, own name, name from the map or type, in this order.
		std::vector<KnownMonster> FindMonsters(const std::string& wanted)
		{
			const auto all = Everyone();
			const bool number = !wanted.empty() && wanted.size() < 9 && std::all_of(wanted.begin(), wanted.end(), [](unsigned char letter) { return std::isdigit(letter); });
			const auto having = [&](const auto& test) {
				std::vector<KnownMonster> found;
				std::copy_if(all.begin(), all.end(), std::back_inserter(found), test);
				return found;
			};
			std::vector<KnownMonster> found;
			if (number)
				found = having([&](const KnownMonster& one) { return one.index == std::stoi(wanted); });
			for (const auto text : { &KnownMonster::text, static_cast<std::string KnownMonster::*>(&Monster::name),
					static_cast<std::string KnownMonster::*>(&Monster::targetname), static_cast<std::string KnownMonster::*>(&Monster::classname) })
				if (found.empty())
					found = having([&](const KnownMonster& one) { return Lower(one.*text) == Lower(wanted); });
			return found;
		}

		void RenameMonster(const Args& args)
		{
			if (args.empty() || args[0].empty()) {
				Print("Usage: hli_npc_rename <number or name> <new name>");
				Print("Without a new name, removes the name. If the old name has spaces, put it in quotes.");
				return;
			}
			if (NoData())
				return;
			const auto found = FindMonsters(args[0]);
			if (found.empty()) {
				Print("There's no monster \"" + args[0] + "\" here. hli_npc_track_all 1 and hli_npc_track_list show their numbers.");
				return;
			}
			if (found.size() > 1) {
				Print("There are " + std::to_string(found.size()) + " of \"" + args[0] + "\". Use the number of one of them:");
				for (const auto& one : found)
					Print(NumberAndText(one));
				return;
			}
			Rename(found[0], Join(args, 1));
			if (const auto now = Again(found[0]))
				Print(NumberAndText(found[0]) + " is now " + now->text);
		}

		void ForgetTracked(const Args&)
		{
			filter::types.Clear();
			if (InDemo()) {
				demo::ForgetChoices();
				demo::ForgetNames();
			} else {
				track::Clear();
			}
			if (On(cvars.track_all))
				Print("hli_npc_track_all is still 1, so the monsters are shown.");
		}

		void ListTracked(const Args&)
		{
			if (NoData())
				return;
			bool any = false;
			const auto print = [&](const std::string& text) {
				Print(text);
				any = true;
			};
			for (const auto& monster : Everyone())
				if (monster.tracked)
					print(NumberAndText(monster));
			if (!InDemo())
				for (const auto& record : track::All()) {
					if (!record.entity.Get())
						print(track::Label(record) + (record.last_map.empty() ? " (not here)" : " (not here, last seen on " + record.last_map + ")"));
					else if (record.choice == Choice::HIDDEN)
						print(std::to_string(record.entity.index) + ": " + track::Label(record) + " (hidden)");
					else if (record.choice == Choice::NONE && !On(cvars.track_all) && !filter::types.Matches({ record.classname, record.targetname, record.name }))
						print(std::to_string(record.entity.index) + ": " + track::Label(record) + " (only named, not tracked)");
				}
			if (!any)
				Print("No monsters are tracked.");
		}

		void LeaveOut(const Args& args)
		{
			const auto name = Join(args);
			if (!filter::Valid(name)) {
				Print("Usage: hli_npc_track_exclude <type or name>");
				Print("* is any text, such as monster_human_*. The name can't have | in it.");
				return;
			}
			if (!filter::left_out.Add(name)) {
				Print("\"" + name + "\" is already left out.");
				return;
			}
			const auto all = Everyone();
			const auto count = std::count_if(all.begin(), all.end(), [&](const KnownMonster& one) {
				return filter::Matches(name, { one.classname, one.targetname, one.name });
			});
			Print("hli_npc_track_all leaves out \"" + name + "\". Monsters like that here now: " + std::to_string(count));
		}

		void DontLeaveOut(const Args& args)
		{
			const auto name = Join(args);
			Print("\"" + name + (filter::left_out.Remove(name) ? "\" isn't left out anymore." : "\" isn't in the list. hli_npc_track_exclude_list shows it."));
		}

		void ListLeftOut(const Args&)
		{
			const auto names = filter::left_out.Names();
			for (const auto& name : names)
				Print(name);
			if (names.empty())
				Print("Nothing is left out.");
		}

		void AddDefaults(const Args&)
		{
			filter::AddDefaults();
			std::string text;
			for (const auto& name : filter::left_out.Names())
				text += (text.empty() ? "" : ", ") + name;
			Print("Left out: " + text);
		}

		void Status(const Args&)
		{
			if (On(cvars.hide))
				Print("Everything is hidden. hli_hide 0 shows it again.");
			if (InDemo()) {
				Print(demo::HasData() ? "This demo has data from hlinspect." : NO_DATA);
				return;
			}
			const auto found = game::Describe();
			Print("Game build: " + std::to_string(api->build_number(plugin)));
			Print("Monsters: " + found.monsters);
			Print("Routes: " + found.routes);
			Print("Sounds: " + found.sounds);
			Print("Nodes: " + found.nodes);
			Print("Squads: " + found.squads);
			Print("Nihilanth: " + found.nihilanth);
		}

		// The names can have spaces, so these take all that is typed as the name.
		void PresetCommand(const Args& args, const char* usage, std::string (*run)(const std::string& name))
		{
			const auto name = Join(args);
			Print(name.empty() ? std::string("Usage: ") + usage : run(name));
		}

		void ListPresets(const Args&)
		{
			for (const auto& preset : presets::All())
				Print(preset.name + (preset.map.empty() ? "" : " (for " + preset.map + ")") + (presets::IsLoaded(preset) ? ", loaded" : ""));
			if (presets::All().empty())
				Print("There are no presets. hli_preset_save <name> makes one.");
		}

		void SetPresetMap(const Args& args)
		{
			if (args.empty() || args[0].empty()) {
				Print("Usage: hli_preset_map <preset> [maps]");
				Print("The preset loads by itself on these maps, such as c1a4/c1a4i. * is any text, such as c1a*. Without a map, it only loads when you choose it.");
				Print("If the name of the preset has spaces, put it in quotes.");
				return;
			}
			Print(presets::SetMaps(args[0], Join(args, 1)));
		}

		const struct Command
		{
			const char* name;
			void (*run)(const Args& args);
		} COMMANDS[] = {
			{ "hli_menu", [](const Args&) { input::ToggleMenu(); } },
			{ "hli_pick", [](const Args&) {
				const auto text = input::StartPicking();
				if (!text.empty())
					Print(text);
			} },
			{ "hli_npc_track_add", [](const Args&) { TrackAimed(nullptr); } },
			{ "hli_npc_track_name", [](const Args& args) {
				const auto name = Join(args);
				TrackAimed(&name);
			} },
			{ "hli_npc_rename", RenameMonster },
			{ "hli_npc_track_del", ForgetTracked },
			{ "hli_npc_track_list", ListTracked },
			{ "hli_npc_track_exclude", LeaveOut },
			{ "hli_npc_track_exclude_del", DontLeaveOut },
			{ "hli_npc_track_exclude_list", ListLeftOut },
			{ "hli_npc_track_exclude_clear", [](const Args&) { filter::left_out.Clear(); } },
			{ "hli_npc_track_exclude_defaults", AddDefaults },
			{ "hli_cine_radius_all", [](const Args&) { ShowAllRadius(true); } },
			{ "hli_cine_radius_nearest_add", [](const Args&) {
				if (!NoData())
					ShowNearestRadius();
			} },
			{ "hli_cine_radius_nearest_del", [](const Args&) { HideNearestRadius(); } },
			{ "hli_cine_radius_clear", [](const Args&) { ShowAllRadius(false); } },
			{ "hli_preset_save", [](const Args& args) { PresetCommand(args, "hli_preset_save <name>", presets::Save); } },
			{ "hli_preset_load", [](const Args& args) { PresetCommand(args, "hli_preset_load <name>", presets::Load); } },
			{ "hli_preset_delete", [](const Args& args) { PresetCommand(args, "hli_preset_delete <name>", presets::Delete); } },
			{ "hli_preset_map", SetPresetMap },
			{ "hli_preset_list", ListPresets },
			{ "hli_status", Status },
		};

		void BXT_CALL Run(bxt_plugin*, int argc, const char* const* argv, void* user)
		{
			static_cast<const Command*>(user)->run(Args(argv, argv + argc));
		}
	}

	bool AddCommands()
	{
		for (const auto& command : COMMANDS)
			if (!api->command(plugin, command.name, Run, const_cast<Command*>(&command))) {
				Print(std::string("hlinspect can't add the command ") + command.name + ", because something else has this name.");
				return false;
			}
		return true;
	}
}
