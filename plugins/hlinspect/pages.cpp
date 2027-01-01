#include "pages.hpp"

#include <algorithm>
#include <cctype>

#include "filter.hpp"
#include "input.hpp"
#include "names.hpp"
#include "presets.hpp"
#include "track.hpp"

namespace hli
{
	namespace
	{
		using Kind = Row::Kind;
		enum Tab { MONSTERS, SHOW, PRESETS, OPTIONS };

		std::optional<KnownMonster> selected; // It can be gone by now.
		std::string selected_preset; // Its name.

		Row Header(const std::string& text)
		{
			return { Kind::HEADER, text };
		}

		Row Fact(const std::string& text, const std::string& value)
		{
			return { Kind::FACT, text, value, "", &GRAY };
		}

		Row Note(const std::string& text)
		{
			return { Kind::FACT, text, "", "", &GRAY };
		}

		Row Switch(const std::string& text, bool on, const std::string& help, const std::function<void(bool on)>& set)
		{
			Row row{ Kind::VALUE, text, on ? "on" : "off", help, &WHITE, on ? &GREEN : &GRAY };
			row.change = [on, set](bool) { set(!on); };
			return row;
		}

		Row Variable(const std::string& text, bxt_cvar* cvar, const std::string& help, bool available = true)
		{
			auto row = Switch(text, On(cvar), help, [cvar](bool on) { Set(cvar, on ? "1" : "0"); });
			row.available = available;
			return row;
		}

		Row Button(const std::string& text, const std::string& help, const std::function<void()>& run)
		{
			Row row{ Kind::VALUE, text, "", help };
			row.change = [run](bool) { run(); };
			return row;
		}

		Row Slider(const std::string& text, bxt_cvar* cvar, float min, float max, float step, const std::string& unit, const std::string& help)
		{
			Row row{ Kind::SLIDER, text, "", help };
			row.number = Number(cvar, min, max);
			row.value = Short(row.number) + unit;
			row.min = min;
			row.max = max;
			row.step = step;
			row.set = [cvar](float value) { Set(cvar, Short(value)); };
			return row;
		}

		void AskForName(const KnownMonster& monster)
		{
			Row row{ Kind::VALUE, "Name" };
			row.types = [monster](const std::string& name) { Rename(monster, name); };
			row.typed_first = monster.name;
			menu.Type(row);
		}

		std::string NumberAndText(const KnownMonster& monster)
		{
			return std::to_string(monster.index) + ": " + monster.text;
		}

		void AddSquad(std::vector<Row>& rows, const std::vector<KnownMonster>& all, const KnownMonster& monster)
		{
			if (!monster.leader)
				return;
			const auto header = rows.size();
			for (const auto& other : all) {
				if (other.leader != monster.leader)
					continue;
				const bool leads = other.index == *monster.leader;
				Row row{ Kind::VALUE, NumberAndText(other), leads ? "leader" : "", "Click it to select this one.", other.Same(monster) ? &ACCENT : &WHITE, &ACCENT };
				row.change = [other](bool) { pages::Select(other); };
				rows.push_back(row);
			}
			rows.insert(rows.begin() + header, Header("Squad of " + std::to_string(rows.size() - header)));
		}

		std::vector<KnownMonster> EveryoneWithSquads()
		{
			scene::Want want;
			want.squad = true;
			return Everyone(want);
		}

		std::vector<Row> Details(const std::vector<KnownMonster>& all, KnownMonster monster)
		{
			std::vector<Row> rows = { Header(NumberAndText(monster)) };
			rows.push_back(Switch("Track this monster", monster.tracked, "Its text, route, lines and box are only in the level while it's tracked. The tab Show has what you see of them.",
				[monster](bool on) { Track(monster, on); }));
			Row name{ Kind::VALUE, "Name", monster.name.empty() ? "click to type" : monster.name, "A name that is easier to find. An empty name brings back the old one.",
				&WHITE, monster.name.empty() ? &GRAY : &WHITE };
			name.types = [monster](const std::string& text) { Rename(monster, text); };
			name.typed_first = monster.name;
			rows.push_back(name);
			rows.push_back(Switch("Track its type", IsTypeTracked(monster.classname), "All of " + monster.classname + ", also the ones that appear later.",
				[monster](bool on) { TrackType(monster.classname, on); }));
			if (!ReadMind(monster))
				return rows;

			rows.push_back(Header("What it's doing"));
			if (monster.state)
				rows.push_back(Fact("State", StateName(*monster.state)));
			if (const auto& nihilanth = monster.nihilanth) {
				rows.push_back(Fact("Level", std::to_string(nihilanth->level)));
				rows.push_back(Fact("Irritation", std::to_string(nihilanth->irritation)));
				rows.push_back(Fact("Spheres", std::to_string(nihilanth->spheres)));
			} else {
				if (monster.schedule)
					rows.push_back(Fact("Schedule", *monster.schedule));
				if (monster.task)
					rows.push_back(Fact("Task", TaskName(*monster.task) + " (" + Short(monster.task_data) + ")"));
			}
			if (monster.interruptible)
				rows.push_back(Fact("Its script can be interrupted", *monster.interruptible ? "yes" : "no"));
			if (monster.pvs)
				rows.push_back(Fact("In PVS", *monster.pvs ? "yes" : "no"));
			char place[96];
			std::snprintf(place, sizeof(place), "%.1f %.1f %.1f", monster.origin.x, monster.origin.y, monster.origin.z);
			rows.push_back(Fact("Position", place));
			if (!monster.targetname.empty())
				rows.push_back(Fact("Name in the map", monster.targetname));

			AddSquad(rows, all, monster);

			if (monster.spawnflags) {
				rows.push_back(Header("Spawn flags: " + std::to_string(*monster.spawnflags)));
				const auto flags = SpawnFlags(monster.classname, *monster.spawnflags);
				for (const auto& flag : flags)
					rows.push_back(Fact(flag.name, std::to_string(flag.value)));
				if (flags.empty())
					rows.push_back(Note("None"));
			}
			return rows;
		}

		Row MonsterRow(const KnownMonster& monster)
		{
			const bool all = On(cvars.track_all), on = monster.tracked;
			Row row{ Kind::VALUE, "  " + NumberAndText(monster), on ? (all ? "hide" : "remove") : all ? "show" : "track",
				"Click it to see what it's doing. A right click shows what you can do.", on || !all ? &WHITE : &GRAY, on ? &GRAY : &GREEN };
			row.follows = true;
			row.change = [monster](bool) { pages::Select(monster); };
			row.press = [monster, on] { Track(monster, !on); };
			row.press_help = on ? "Nothing about this monster is in the level then." : "Shows this monster in the level.";
			const bool type = IsTypeTracked(monster.classname);
			row.choices = {
				{ on ? "Stop tracking it" : "Track it", row.press },
				{ "Track only this one", [monster] { StopTracking(); Track(monster, true); } },
				{ (type ? "Stop tracking all of " : "Track all of ") + monster.classname, [monster, type] { TrackType(monster.classname, !type); } },
				{ "Rename", [monster] { AskForName(monster); } },
			};
			if (!InDemo())
				for (const auto record : track::CouldBe(monster.entity)) {
					constexpr size_t MOST = 12;
					if (row.choices.size() < MOST)
						row.choices.push_back({ "This is " + track::PlainLabel(record->name, record->classname, record->targetname),
							[id = record->id, entity = monster.entity] { track::Recognize(id, entity); } });
				}
			row.selected = selected && monster.Same(*selected);
			return row;
		}

		Row TypeRow(const std::string& type, size_t count, const std::string& value, bool on)
		{
			Row row{ Kind::VALUE, type + " (" + std::to_string(count) + ")", value,
				on ? "All monsters like that, also the ones that appear later." : "No monsters like that anymore, also the ones that appear later.", &ACCENT, on ? &GREEN : &GRAY };
			row.change = [type, on](bool) { TrackType(type, on); };
			row.press = [type, on] { TrackType(type, on); };
			return row;
		}

		using Group = std::pair<std::string, std::vector<const KnownMonster*>>;

		// Takes the monsters that are in one of the groups away from the others.
		std::vector<Group> TakeGroups(const std::vector<std::string>& types, std::vector<const KnownMonster*>& monsters)
		{
			std::vector<Group> groups;
			for (const auto& type : types) {
				Group group{ type, {} };
				std::vector<const KnownMonster*> rest;
				for (const auto monster : monsters)
					(filter::Matches(type, { monster->classname, monster->targetname, monster->name }) ? group.second : rest).push_back(monster);
				monsters = rest;
				groups.push_back(group);
			}
			// The ones that aren't on this map are less interesting.
			std::stable_sort(groups.begin(), groups.end(), [](const Group& a, const Group& b) { return !a.second.empty() && b.second.empty(); });
			return groups;
		}

		void AddGroups(std::vector<Row>& rows, const std::vector<Group>& groups, const std::string& value, bool on)
		{
			for (const auto& group : groups) {
				rows.push_back(TypeRow(group.first, group.second.size(), value, on));
				for (const auto monster : group.second)
					rows.push_back(MonsterRow(*monster));
			}
		}

		std::vector<std::string> TypesOf(const std::vector<const KnownMonster*>& monsters)
		{
			std::vector<std::string> types;
			for (const auto monster : monsters)
				if (std::find(types.begin(), types.end(), monster->classname) == types.end())
					types.push_back(monster->classname);
			return types;
		}

		// The tracked monsters are first, so that they are easy to find. With all of them tracked, it's about the hidden ones.
		std::vector<Row> MonsterList(const std::vector<KnownMonster>& monsters)
		{
			const bool all = On(cvars.track_all);
			std::vector<const KnownMonster*> tracked, others;
			for (const auto& monster : monsters)
				(monster.tracked ? tracked : others).push_back(&monster);

			std::vector<Row> rows = { Header("Tracked: " + std::to_string(tracked.size())) };
			// The ones without a group are before the groups, so that they don't look like a part of the last one.
			const auto tracked_groups = TakeGroups(all ? TypesOf(tracked) : filter::types.Names(), tracked);
			for (const auto monster : tracked)
				rows.push_back(MonsterRow(*monster));
			AddGroups(rows, tracked_groups, all ? "hide type" : "remove type", false);
			if (rows.size() == 1)
				rows.push_back(Note("Nothing yet. Click \"track\"."));

			// Monsters that were here before, but can't be told from others in this save, or are gone.
			std::vector<Row> missing;
			if (!InDemo())
				for (const auto& record : track::All())
					if (record.choice == Choice::TRACKED && !record.entity.Get() && record.samples.count(presets::CurrentMap())) {
						Row row{ Kind::VALUE, "  " + track::PlainLabel(record.name, record.classname, record.targetname), "forget",
							"If you see it, right click it in this list and choose \"This is\". Then it's found the next time.", &GRAY, &GRAY };
						row.change = [](bool) { menu.Tell("It isn't found here. Right click the right monster in this list and choose \"This is\"."); };
						row.press = [id = record.id] { track::Forget(id); };
						row.press_help = "Stops looking for this monster. A preset that has it still does.";
						missing.push_back(row);
					}
			if (!missing.empty()) {
				rows.push_back(Header("Tracked, but not found here: " + std::to_string(missing.size())));
				rows.insert(rows.end(), missing.begin(), missing.end());
			}

			rows.push_back(Header((all ? "Hidden: " : "Others here: ") + std::to_string(others.size())));
			const auto other_groups = TakeGroups(all ? filter::left_out.Names() : TypesOf(others), others);
			for (const auto monster : others)
				rows.push_back(MonsterRow(*monster));
			AddGroups(rows, other_groups, all ? "show type" : "track type", true);

			Row add{ Kind::VALUE, all ? "Hide a type or a name" : "Track a type or a name", "click to type",
				"Such as monster_scientist. * is any text, so monster_human_* is for all of the soldiers.", &WHITE, &GRAY };
			add.types = [all](const std::string& name) {
				if (name.empty())
					return;
				if (filter::Valid(name))
					TrackType(name, !all);
				menu.Tell(!filter::Valid(name) ? "The name can't have | in it." : (all ? "Hidden: " : "Tracked: ") + name);
			};
			rows.push_back(add);
			if (all && !filter::HasDefaults())
				rows.push_back(Button("Hide the usual ones again", "Cockroaches, barnacles, satchel charges and turrets. The other hidden ones stay.", filter::AddDefaults));
			return rows;
		}

		Lists MonstersTab()
		{
			const auto problem = Problem();
			if (!problem.empty())
				return { { Header("Monsters"), Note(problem) } };
			const auto all = Everyone();
			std::vector<Row> details = { Header("Details"), Note("Click a monster in the list or in the level.") };
			for (const auto& monster : all)
				if (selected && monster.Same(*selected))
					details = Details(EveryoneWithSquads(), monster);
			return { MonsterList(all), details };
		}

		Lists ShowTab()
		{
			const char* const DEAD[] = { "none", "died while playing", "all" };
			constexpr int DEAD_COUNT = 3;
			const int dead = static_cast<int>(Number(cvars.dead, 0, DEAD_COUNT - 1));
			Row dead_row{ Kind::VALUE, "Dead monsters", DEAD[dead], "The ones that died while playing, or also the ones that the map places dead." };
			dead_row.change = [=](bool forward) { Set(cvars.dead, std::to_string((dead + (forward ? 1 : DEAD_COUNT - 1)) % DEAD_COUNT)); };
			const bool scripts = On(cvars.cine), nodes = On(cvars.nodes);
			auto radius = Switch("Radius of all of them", AllRadius(), "How far each sequence looks for its monster.", ShowAllRadius);
			radius.available = scripts;
			return {
				{
					Header("Tracked monsters"),
					Variable("Text", cvars.text, "What each tracked monster thinks and does."),
					Variable("Spawn flags in the text", cvars.spawnflags, "What the map says about the monster, such as that it waits until you provoke it."),
					dead_row,
					Variable("Squads and their leaders", cvars.squads, "Yellow lines go to the leader of each squad, which has a pyramid above it."),
					Variable("Routes", cvars.routes, "Green lines show where monsters are going."),
					Variable("Boxes", cvars.bbox, "Green boxes show how big each monster is for the game."),
					Header("Sounds"),
					Variable("Sounds that monsters can hear", cvars.sounds, "The kind of each sound, at the place where it is."),
					Variable("How far the sounds are heard", cvars.sound_range, "Circles around each sound. Monsters with normal hearing hear it inside of them."),
					Variable("Lines to the sound a monster hears", cvars.sound_links, "Blue lines go from each monster to the first sound that it hears."),
				},
				{
					Header("Scripted sequences"),
					Variable("Scripted sequences", cvars.cine, "Red pyramids. They are upside down if the sequence can be interrupted."),
					Variable("Lines to their monsters", cvars.cine_possess, "Red lines go from each sequence to the monster that plays it.", scripts),
					radius,
					Header("Nodes"),
					Variable("Node graph", cvars.nodes, "The places that monsters use to find their way."),
					Variable("Links between the nodes", cvars.node_links, "Lines between the nodes, and boxes around what can be in the way, such as doors.", nodes),
					Variable("Nodes for Gonarch", cvars.bigmomma, "Where Gonarch goes, as big pink pyramids."),
					Header("Everything"),
					Variable("Hide everything", cvars.hide, "Hides all of this without changing the settings. The menu stays."),
					Variable("Save the data in demos", cvars.demo, "Demos that you record have all of this, so you can turn it on when you watch them."),
				},
			};
		}

		void SavePreset(const std::string& name)
		{
			menu.Tell(presets::Save(name));
			if (presets::Find(name))
				selected_preset = name;
		}

		void RenamePreset(const std::string& name, const std::string& new_name)
		{
			menu.Tell(presets::Rename(name, new_name));
			if (!presets::Find(name))
				selected_preset = new_name;
		}

		Row PresetRow(const presets::Preset& preset, const std::string& map)
		{
			const auto name = preset.name;
			const bool loaded = presets::IsLoaded(preset), here = presets::IsFor(preset, map);
			Row row{ Kind::VALUE, name + (preset.map.empty() || SameName(name, preset.map) ? "" : " (" + preset.map + ")"), loaded ? "load again" : "load",
				"Click it to see what it has. A right click shows what you can do.", here ? &ACCENT : &WHITE, loaded ? &GRAY : &GREEN };
			row.follows = true;
			row.selected = SameName(name, selected_preset);
			row.change = [name](bool) { selected_preset = name; };
			row.press = [name] { selected_preset = name; menu.Tell(presets::Load(name)); };
			row.press_help = "Tracks and shows what this preset has, instead of what you have now.";
			row.choices = {
				{ "Load it", row.press },
				{ "Replace it with what you have now", [name] { SavePreset(name); } },
				{ "Delete it", [name] { menu.Tell(presets::Delete(name)); } },
			};
			if (!map.empty() && !here)
				row.choices.insert(row.choices.begin() + 2, { (preset.map.empty() ? "Load it by itself on " : "Also load it by itself on ") + map,
					[name, maps = preset.map.empty() ? map : preset.map + "/" + map] { menu.Tell(presets::SetMaps(name, maps)); } });
			return row;
		}

		std::vector<Row> PresetDetails(const presets::Preset& preset)
		{
			const auto name = preset.name;
			std::vector<Row> rows = { Header(name) };
			rows.push_back(Button("Load it", "Tracks and shows what this preset has, instead of what you have now.", [name] { menu.Tell(presets::Load(name)); }));
			rows.push_back(Button("Replace it with what you have now", "Saves what you track and show now in this preset.", [name] { SavePreset(name); }));
			Row map{ Kind::VALUE, "Loads by itself on", preset.map.empty() ? "no map" : preset.map,
				"Maps with / between them, such as c1a4/c1a4i. * is any text: c1a* is for all maps that start like that, and only * is for all without their own preset.",
				&WHITE, preset.map.empty() ? &GRAY : &WHITE };
			map.types = [name](const std::string& text) { menu.Tell(presets::SetMaps(name, text)); };
			map.typed_first = preset.map.empty() ? presets::CurrentMap() : preset.map;
			rows.push_back(map);
			Row rename{ Kind::VALUE, "Name of the preset", name, "Click it to type another name." };
			rename.types = [name](const std::string& text) { RenamePreset(name, text); };
			rename.typed_first = name;
			rows.push_back(rename);
			rows.push_back(Button("Delete it", "What you track and show now stays.", [name] { menu.Tell(presets::Delete(name)); }));

			rows.push_back(Header("What it has"));
			for (const auto& fact : presets::Describe(preset))
				rows.push_back(Fact(fact.first, fact.second));
			return rows;
		}

		Lists PresetsTab()
		{
			const auto map = presets::CurrentMap();
			const auto& all = presets::All();
			std::vector<Row> rows = { Header(map.empty() ? "Presets" : "Presets, this map is " + map) };
			Row save{ Kind::VALUE, "Save as a new preset", "click to type", "Saves the monsters and types that you track, and everything in the tab Show.", &WHITE, &GRAY };
			save.types = [](const std::string& name) {
				if (presets::Find(name))
					menu.Tell("There's already a preset with this name. Right click it to replace it.");
				else if (!name.empty())
					SavePreset(name);
			};
			const bool taken = presets::Find(map) || std::any_of(all.begin(), all.end(), [&](const auto& preset) { return presets::IsFor(preset, map); });
			save.typed_first = taken ? "" : map;
			rows.push_back(save);
			rows.push_back(Variable("Load the preset of a map by itself", cvars.preset_auto, "When you enter a map that has a preset. Loading a save on the same map doesn't load it again."));

			rows.push_back(Header("Saved: " + std::to_string(all.size())));
			std::vector<const presets::Preset*> sorted;
			for (const auto& preset : all)
				sorted.push_back(&preset);
			// The ones for this map are the most interesting.
			std::stable_sort(sorted.begin(), sorted.end(), [&](const auto a, const auto b) { return presets::IsFor(*a, map) && !presets::IsFor(*b, map); });
			for (const auto preset : sorted)
				rows.push_back(PresetRow(*preset, map));
			if (all.empty())
				rows.push_back(Note("None yet."));

			const auto chosen = presets::Find(selected_preset);
			return { rows, chosen ? PresetDetails(*chosen) : std::vector<Row>{ Header("Details"), Note("Click a preset in the list.") } };
		}

		// For something that the player drags. The value is empty while it's automatic.
		Row Automatic(const std::string& text, bxt_cvar* cvar, const std::string& how)
		{
			const bool own = !Text(cvar).empty();
			Row row{ Kind::VALUE, text, own ? "yours" : "automatic", how + " A click brings back the normal one." };
			row.change = [cvar, own, how](bool) {
				if (own)
					Set(cvar, "");
				else
					menu.Tell(how);
			};
			return row;
		}

		Lists OptionsTab()
		{
			std::vector<Row> keys = { Header("Keybinds") };
			for (int i = 1; i < static_cast<int>(Action::COUNT); ++i) {
				const auto action = static_cast<Action>(i);
				const auto key = menu.KeyOf(action);
				Row row{ Kind::KEY, ActionName(action), key.empty() ? "none" : key, ActionHelp(action), &WHITE, key.empty() ? &GRAY : &ACCENT };
				row.action = action;
				keys.push_back(row);
			}
			keys.push_back(Button("Reset the keybinds", "All of these get the key that they had at first.", [] { Set(cvars.menu_keys, ""); }));
			return { {
				Header("Look"),
				Slider("Transparency", cvars.menu_transparency, 0, 100, 5, "%", "How much you see through the menu. The text stays as it is."),
				Variable(ActionName(Action::KEEP_POINTER), cvars.menu_keep_pointer, ActionHelp(Action::KEEP_POINTER)),
				Slider("Pointer speed", cvars.menu_speed, 0.1f, 5, 0.1f, "", "How fast the mouse moves the pointer in the menu."),
				Automatic("Position", cvars.menu_position, "Drag the top of the menu to move it."),
				Automatic("Size", cvars.menu_size, "Drag an edge or a corner of the menu to change its size."),
			}, keys };
		}

		class Pages : public MenuHost
		{
		public:
			std::vector<std::string> Tabs() override { return { "Monsters", "Show", "Presets", "Options" }; }

			Lists Rows(int tab) override
			{
				return tab == MONSTERS ? MonstersTab() : tab == SHOW ? ShowTab() : tab == PRESETS ? PresetsTab() : OptionsTab();
			}

			bool Enabled(Action button) override
			{
				return (button != Action::TRACK && button != Action::RENAME && button != Action::TRACK_TYPE) || pages::Selected();
			}

			bool IsOn(Action button) override
			{
				const auto monster = pages::Selected();
				switch (button) {
				case Action::TRACK: return monster && monster->tracked;
				case Action::TRACK_TYPE: return monster && IsTypeTracked(monster->classname);
				case Action::TRACK_ALL: return On(cvars.track_all);
				case Action::KEEP_POINTER: return On(cvars.menu_keep_pointer);
				case Action::HIDE: return On(cvars.hide);
				default: return false;
				}
			}

			std::string Run(Action button) override
			{
				const auto toggle = [](bxt_cvar* cvar) { Set(cvar, On(cvar) ? "0" : "1"); };
				const auto monster = pages::Selected();
				switch (button) {
				case Action::PICK: return input::StartPicking();
				case Action::TRACK:
					if (monster)
						Track(*monster, !monster->tracked);
					break;
				case Action::RENAME: menu.ShowTab(MONSTERS); break;
				case Action::TRACK_TYPE:
					if (monster)
						TrackType(monster->classname, !IsTypeTracked(monster->classname));
					break;
				case Action::TRACK_ALL: toggle(cvars.track_all); break;
				case Action::STOP_ALL: StopTracking(); break;
				case Action::KEEP_POINTER: toggle(cvars.menu_keep_pointer); break;
				case Action::HIDE: toggle(cvars.hide); break;
				default: break;
				}
				return "";
			}

			std::string Keys() override { return Text(cvars.menu_keys); }
			void SetKeys(const std::string& keys) override { Set(cvars.menu_keys, keys); }
			std::string Position() override { return Text(cvars.menu_position); }
			void SetPosition(const std::string& position) override { Set(cvars.menu_position, position); }
			std::string Size() override { return Text(cvars.menu_size); }
			void SetSize(const std::string& size) override { Set(cvars.menu_size, size); }
			float Transparency() override { return Number(cvars.menu_transparency, 0, 100) / 100; }
			std::vector<std::string> PlayerKeys() override { return input::PlayerKeys(); }
			bool KeysNeedPointer() override { return !InDemo(); }
			bool KeepsPointer() override { return On(cvars.menu_keep_pointer); }
			double Time() override { return Now(); }
		};

		Pages host;
	}

	Menu menu(host);

	std::optional<KnownMonster> pages::Selected()
	{
		if (!selected || !menu.IsOpen())
			return std::nullopt;
		return Again(*selected);
	}

	void pages::Select(const KnownMonster& monster)
	{
		if (!selected || !monster.Same(*selected))
			menu.ScrollToTop(true);
		selected = monster;
	}

	void pages::Forget()
	{
		selected.reset();
	}
}
