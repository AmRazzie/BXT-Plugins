#include "pages.hpp"

#include <algorithm>
#include <cctype>

#include "filter.hpp"
#include "input.hpp"
#include "names.hpp"

namespace hli
{
	namespace
	{
		using Kind = Row::Kind;
		enum Tab { MONSTERS, SHOW, FILTERS, OPTIONS };

		std::optional<KnownMonster> selected; // It can be gone by now.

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

		void ToggleType(const std::string& classname)
		{
			if (!filter::Remove(classname))
				filter::Add(classname);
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

		std::vector<Row> Details(const std::vector<KnownMonster>& all, KnownMonster monster)
		{
			std::vector<Row> rows = { Header(NumberAndText(monster)) };
			rows.push_back(Switch("Always show its text", monster.tracked, "It has its text also if a filter leaves it out, or if \"Text next to all\" is off.",
				[monster](bool on) { Track(monster, on); }));
			Row name{ Kind::VALUE, "Name", monster.name.empty() ? "click to type" : monster.name, "A name that is easier to find. An empty name brings back the old one.",
				&WHITE, monster.name.empty() ? &GRAY : &WHITE };
			name.types = [monster](const std::string& text) { Rename(monster, text); };
			name.typed_first = monster.name;
			rows.push_back(name);
			rows.push_back(Switch("Leave out this type", filter::Has(monster.classname),
				"No text, routes and sound lines for " + monster.classname + ". The tab Filters has everything that is left out.",
				[monster](bool) { ToggleType(monster.classname); }));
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

		Lists MonstersTab()
		{
			const auto problem = Problem();
			if (!problem.empty())
				return { { Header("Monsters"), Note(problem) } };
			scene::Want want;
			want.squad = true;
			want.route = true; // Any of these also reads the state. This is the fastest one.
			const auto all = Everyone(want);
			std::vector<Row> list = { Header("Monsters here: " + std::to_string(all.size())) };
			std::vector<Row> details = { Header("Details"), Note("Click a monster in the list or in the level.") };
			for (const auto& monster : all) {
				Row row{ Kind::VALUE, NumberAndText(monster), monster.state ? StateName(*monster.state) : "",
					"Gray ones are left out by a filter. A right click shows what you can do.", LeftOut(monster) ? &GRAY : &WHITE, &GRAY };
				row.follows = true;
				row.change = [monster](bool) { pages::Select(monster); };
				row.choices = {
					{ monster.tracked ? "Don't always show its text" : "Always show its text", [monster] { Track(monster, !monster.tracked); } },
					{ "Rename", [monster] { AskForName(monster); } },
					{ filter::Has(monster.classname) ? "Don't leave out " + monster.classname : "Leave out " + monster.classname, [monster] { ToggleType(monster.classname); } },
				};
				if (selected && monster.Same(*selected)) {
					row.selected = true;
					details = Details(all, monster);
				}
				list.push_back(row);
			}
			return { list, details };
		}

		Lists ShowTab()
		{
			const char* const DEAD[] = { "none", "died while playing", "all" };
			constexpr int DEAD_COUNT = 3;
			const int dead = static_cast<int>(Number(cvars.dead, 0, DEAD_COUNT - 1));
			Row dead_row{ Kind::VALUE, "Dead monsters", DEAD[dead], "The ones that died while playing, or also the ones that the map places dead." };
			dead_row.change = [dead](bool forward) { Set(cvars.dead, std::to_string((dead + (forward ? 1 : DEAD_COUNT - 1)) % DEAD_COUNT)); };
			const bool scripts = On(cvars.cine), nodes = On(cvars.nodes);
			auto radius = Switch("Radius of all of them", AllRadius(), "How far each sequence looks for its monster.", ShowAllRadius);
			radius.available = scripts;
			return {
				{
					Header("Monsters"),
					Variable("Text next to all monsters", cvars.track_all, "What every monster thinks and does. The filters leave some of them out."),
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

		Lists FiltersTab()
		{
			std::vector<Row> rows = { Header("Left out") };
			for (const auto& name : filter::Names()) {
				Row row{ Kind::VALUE, name, "remove", "Click it to show these monsters again.", &WHITE, &GRAY };
				row.change = [name](bool) { filter::Remove(name); };
				rows.push_back(row);
			}
			if (rows.size() == 1)
				rows.push_back(Note("Nothing"));
			Row add{ Kind::VALUE, "Add a type or a name", "click to type", "Such as monster_scientist. * is any text, so monster_human_* is for all of the soldiers.", &WHITE, &GRAY };
			add.types = [](const std::string& name) {
				if (name.empty())
					return;
				menu.Tell(!filter::Valid(name) ? "The name can't have | in it." : filter::Add(name) ? "Left out: " + name : "\"" + name + "\" is already left out.");
			};
			return { rows, {
				Header("Change the filters"),
				add,
				Button("Add the ones from the start", "Cockroaches, barnacles, satchel charges and turrets. The other filters stay.", filter::AddDefaults),
				Button("Remove all", "Every monster is shown then.", filter::Clear),
				Header("What they do"),
				Note("No text, routes and sound lines."),
				Note("Tracked monsters always have them."),
			} };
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
				Slider("Pointer speed", cvars.menu_speed, 0.1f, 5, 0.1f, "", "How fast the mouse moves the pointer in the menu."),
				Automatic("Position", cvars.menu_position, "Drag the top of the menu to move it."),
				Automatic("Size", cvars.menu_size, "Drag an edge or a corner of the menu to change its size."),
			}, keys };
		}

		class Pages : public MenuHost
		{
		public:
			std::vector<std::string> Tabs() override { return { "Monsters", "Show", "Filters", "Options" }; }

			Lists Rows(int tab) override
			{
				return tab == MONSTERS ? MonstersTab() : tab == SHOW ? ShowTab() : tab == FILTERS ? FiltersTab() : OptionsTab();
			}

			bool Enabled(Action button) override
			{
				return (button != Action::TRACK && button != Action::RENAME && button != Action::LEAVE_OUT) || pages::Selected();
			}

			bool IsOn(Action button) override
			{
				const auto monster = pages::Selected();
				switch (button) {
				case Action::TRACK: return monster && monster->tracked;
				case Action::LEAVE_OUT: return monster && filter::Has(monster->classname);
				case Action::ALL_TEXTS: return On(cvars.track_all);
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
				case Action::LEAVE_OUT:
					if (monster)
						ToggleType(monster->classname);
					break;
				case Action::ALL_TEXTS: toggle(cvars.track_all); break;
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
