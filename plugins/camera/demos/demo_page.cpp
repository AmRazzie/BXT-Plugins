// The tab for demos in the menu.

#include "pages.hpp"

#include <algorithm>
#include <ctime>
#include <set>
#include <utility>

#include "demo.hpp"
#include "demos.hpp"
#include "files.hpp"
#include "scene.hpp"
#include "saved.hpp"
#include "times.hpp"
#include "usage.hpp"

namespace camera
{
	namespace
	{
		bool just_asked = false;

		std::string AskToPlay(const std::string& what)
		{
			return "Click again to play " + what + "." + (game->PlayingDemo() ? "" : " This ends the game that you play now.");
		}

		std::string PlayDemo(const std::string& name)
		{
			if (!Sure(name))
				return AskToPlay("\"" + name + "\"");
			usage::Other("Playing a demo from the list");
			demo::Play(name);
			return "Starting the demo \"" + name + "\".";
		}

		// The first demo is an empty text for the whole folder.
		std::string PlayFolder(const std::vector<DemoFile>& files, const std::string& folder, const std::string& first)
		{
			auto demos = FolderDemos(files, folder, ReadOrder(camera::Text(cvars.demo_sort)));
			if (!first.empty())
				demos.erase(demos.begin(), std::find(demos.begin(), demos.end(), first));
			if (demos.empty())
				return "There are no demos.";
			const auto count = std::to_string(demos.size()) + (demos.size() == 1 ? " demo" : " demos");
			if (!Sure("folder " + folder + "\n" + first))
				return AskToPlay(first.empty() ? "the " + count + " in \"" + folder + "\"" : count + " from \"" + first + "\" on");
			usage::Other("Playing a folder from the list");
			demo::PlayAll(demos, folder);
			return "Playing " + count + ".";
		}

		Row SortRow()
		{
			// Two for each column.
			const std::vector<std::string> values = { "Name, A to Z", "Name, Z to A", "First map, A to Z", "First map, Z to A",
				"Longest first", "Shortest first", "Newest first", "Oldest first" };
			const auto order = ReadOrder(camera::Text(cvars.demo_sort));
			return With({ "Sort demos", nullptr, 0, 0, 1, values, order.column * 2 + order.reversed, [](int value) {
				api->cvar_set(plugin, cvars.demo_sort, OrderText({ static_cast<DemoOrder::Column>(value / 2), value % 2 == 1 }).c_str());
				return std::string();
			} }, "The order of the demos in each folder. A click on a heading of the list changes it too.");
		}

		std::vector<DemoFile> demos;
		double last_read = -100; // When the page asked for them the last time.
		std::set<std::string> open = { demo::FOLDER }; // The folders in the list.

		std::vector<DemoRow> Tree()
		{
			const auto order = ReadOrder(camera::Text(cvars.demo_sort));
			return DemoTree(demos, open, order.column == DemoOrder::NAME && order.reversed);
		}

		// What the game has open can't be changed, and a folder that plays needs all of its demos.
		std::string InUse(const std::string& path)
		{
			if (game->PlayingDemo() && SameName(CurrentDemo(), path))
				return "This demo plays now.";
			const auto playing = demo::PlayingFolder();
			if (playing.count && (playing.folder.empty() || SameName(path.substr(0, playing.folder.size() + 1), playing.folder + "/")))
				return "The folder of this demo plays now.";
			return "";
		}

		class Part : public MenuPart
		{
		public:
			// The files are only read when the page is opened, and after recording one.
			std::vector<Row> Main() override
			{
				constexpr double CLOSED_SECONDS = 0.5;
				static bool recorded = false;
				static std::string sorted;
				const double now = Now();
				const auto order = camera::Text(cvars.demo_sort);
				// The player can have added some in the meantime.
				static bool was_in_front = true;
				const bool in_front = GameInFront();
				if (!std::exchange(was_in_front, in_front) && in_front)
					last_read = -100;
				if (now - last_read > CLOSED_SECONDS || recorded != demo::Recording()) {
					demos = FindDemos(demo::GameFolder());
					sorted.clear();
				}
				if (sorted != order || sorted.empty())
					SortDemos(demos, ReadOrder(order));
				sorted = order;
				last_read = now;
				recorded = demo::Recording();

				const auto playing = demo::PlayingFolder();
				std::vector<Row> rows;
				for (const auto& item : Tree()) {
					const std::string indent(item.depth * 4, ' ');
					const auto path = item.path;
					if (!item.file) {
						const bool is_open = open.count(path) != 0;
						Row row{ indent + (is_open ? "- " : "+ ") + item.name + "/", nullptr, 0, 0, 1, { "" }, 0, [path](int) {
							if (!open.erase(path))
								open.insert(path);
							return std::string();
						} };
						row.columns = { playing.count && playing.folder == path ? std::to_string(playing.at) + " of " + std::to_string(playing.count)
							: std::to_string(item.count) + (item.count == 1 ? " demo" : " demos") };
						row.play_folder = [path] { return PlayFolder(demos, path, ""); };
						row.folder = is_open ? Setting::Folder::OPEN : Setting::Folder::CLOSED;
						rows.push_back(std::move(row));
						continue;
					}
					const auto& file = *item.file;
					const bool plays = game->PlayingDemo() && SameName(demo::name, path);
					Row row{ indent + item.name, nullptr, 0, 0, 1, { "" }, 0, [path](int) { return PlayDemo(path); } };
					row.columns = { file.map, file.seconds > 0 ? TimeText(file.seconds) : "", plays ? "Playing" : DayText(file.Time(), std::time(nullptr)) };
					row.plays = plays;
					row.path = path;
					const auto end = path.rfind('/');
					row.play_folder = [path, folder = end == std::string::npos ? "" : path.substr(0, end)] { return PlayFolder(demos, folder, path); };
					rows.push_back(std::move(row));
				}
				return rows;
			}

			std::vector<Row> Options() override
			{
				auto recorded = Switch("Recorded demos have", cvars.demo_everything, "What's near you", "The whole level");
				recorded.help = "\"The whole level\" also records what is outside your PVS, the parts of the level that the game doesn't send you because you can't see "
					"them from where you are. Then a camera can be anywhere in the demo. The files get bigger.";
				const std::vector<std::string> places = { "map", "demo", "folder" };
				const auto place = std::find(places.begin(), places.end(), LowerText(cvars.default_belongs)) - places.begin();
				Row cameras{ "New cameras are for", nullptr, 0, 0, 1, { "The map", "The demo", "Its folder" }, static_cast<int>(place) % 3, [places](int value) {
					api->cvar_set(plugin, cvars.default_belongs, places[value].c_str());
					return std::string();
				} };
				cameras.show = Show::ALL;
				cameras.help = "Until there is a save for a demo or its folder, new cameras are for this. You can always choose when you save them.";
				Row speed{ "How fast demos play", cvars.demo_speed, demo::LEAST_SPEED, demo::MOST_SPEED, 0.05f };
				speed.help = "1 is normal. Sounds keep their normal speed. Videos that you record have the speed that you see.";
				return {
					SortRow(),
					With(Switch("Sounds in new levels", cvars.demo_reset_sounds, "Continue", "Start again"),
						"Sounds from the level before can get stuck when a demo goes on in a new level. Start again stops them.", Show::ALL),
					recorded,
					With({ "Back, forward seconds", cvars.demo_seconds, 1, 60, 1 }, "How far the buttons for back and forward go in a demo."),
					speed,
					cameras,
				};
			}

			bool Enabled(MenuAction action) override
			{
				const auto playing = demo::PlayingFolder();
				switch (action) {
				case MenuAction::PLAY_FOLDER: return playing.count > 0;
				case MenuAction::PREVIOUS_DEMO: return playing.count > 0 && playing.at > 1;
				case MenuAction::NEXT_DEMO: return playing.at < playing.count;
				case MenuAction::OPEN_FOLDER: return true;
				case MenuAction::RECORD_DEMO: return !game->PlayingDemo();
				default: return game->PlayingDemo();
				}
			}

			std::string Text(MenuAction action) override
			{
				const auto seconds = [] { return NumberText(demo::Seconds()) + " s"; };
				switch (action) {
				case MenuAction::DEMO_PAUSE: return !game->PlayingDemo() ? "" : demo::AtEnd() ? "Play again" : demo::Paused() ? "Resume" : "";
				case MenuAction::PLAY_FOLDER: return demo::PlayingFolder().count ? "Stop folder" : "";
				case MenuAction::DEMO_BACK: return "Back " + seconds();
				case MenuAction::DEMO_FORWARD: return "Forward " + seconds();
				case MenuAction::DEMO_SPEED: return NumberText(demo::Speed()) + "x";
				case MenuAction::RECORD_DEMO: return demo::Recording() ? "Stop demo" : "";
				default: return "";
				}
			}

			bool IsOn(MenuAction action) override
			{
				switch (action) {
				case MenuAction::DEMO_PAUSE: return game->PlayingDemo() && (demo::AtEnd() || demo::Paused());
				case MenuAction::DEMO_SPEED: return demo::Speed() != 1;
				case MenuAction::PLAY_FOLDER: return demo::PlayingFolder().count > 0;
				case MenuAction::RECORD_DEMO: return demo::Recording();
				default: return false;
				}
			}

			std::string Run(MenuAction action) override
			{
				switch (action) {
				case MenuAction::RECORD_DEMO: return RunCommand(demo::RecordCommand);
				case MenuAction::OPEN_FOLDER: {
					// Windows needs a moment, and every further click would open another one.
					constexpr double OPENING_SECONDS = 3;
					static double opened = -100;
					if (Now() - opened < OPENING_SECONDS)
						return "The folder is already opening.";
					opened = Now();
					const auto folder = demo::GameFolder();
					const auto problem = OpenFolder(folder);
					if (!problem.empty())
						opened = -100;
					return problem.empty() ? "Opened the folder \"" + folder.u8string() + "\"." : problem;
				}
				// One click too many when it starts shouldn't stop it.
				case MenuAction::PLAY_FOLDER: return Sure("stop") ? RunCommand(demo::FolderCommand) : "Click again to stop the folder after this demo.";
				case MenuAction::PREVIOUS_DEMO: return RunCommand(demo::PreviousCommand);
				case MenuAction::NEXT_DEMO: return RunCommand(demo::NextCommand);
				case MenuAction::DEMO_BACK: return RunCommand(demo::BackCommand);
				case MenuAction::DEMO_PAUSE: return RunCommand(demo::PauseCommand);
				case MenuAction::DEMO_FORWARD: return RunCommand(demo::ForwardCommand);
				case MenuAction::DEMO_SLOWER: return RunCommand(demo::SlowerCommand);
				case MenuAction::DEMO_FASTER: return RunCommand(demo::FasterCommand);
				case MenuAction::DEMO_SPEED:
					SetNumber(cvars.demo_speed, 1);
					return "";
				default: return "";
				}
			}
		};
	}

	// A click shouldn't end the game or another demo by accident.
	bool Sure(const std::string& what)
	{
		static std::string asked;
		static double asked_at = -100;
		constexpr double ASK_SECONDS = 5;
		const bool sure = asked == what && Now() - asked_at <= ASK_SECONDS;
		just_asked = !sure;
		asked = sure ? "" : what;
		asked_at = Now();
		return sure;
	}

	std::vector<DemoFile> AllDemos()
	{
		return demos;
	}

	void ReadDemos()
	{
		last_read = -100;
	}

	bool DemoAsked()
	{
		return std::exchange(just_asked, false);
	}

	std::string RenameDemo(const std::string& path, const std::string& name)
	{
		const auto folder = path.substr(0, path.rfind('/') + 1);
		if (folder + name == path)
			return "";
		auto wrong = InUse(path);
		if (wrong.empty())
			wrong = RenameDemoFile(demo::GameFolder(), path, name);
		if (!wrong.empty())
			return wrong;
		usage::Other("Renaming a demo");
		ReadDemos();
		Print("Renamed the demo \"" + path + "\" to \"" + folder + name + "\"." + (MoveSaves(path, folder + name) ? ""
			: " Its saved cameras still have the old name, because their files couldn't be changed."));
		return "";
	}

	std::string DeleteDemo(const std::string& path)
	{
		auto wrong = InUse(path);
		if (!wrong.empty())
			return wrong;
		if (!Sure("delete " + path))
			return "Click again to delete \"" + path + "\".";
		usage::Other("Deleting a demo");
		wrong = DeleteDemoFile(demo::GameFolder(), path);
		ReadDemos();
		return wrong.empty() ? "Deleted \"" + path + "\"." : wrong;
	}

	int ShowDemo(const std::string& name)
	{
		for (auto end = name.find('/'); end != std::string::npos; end = name.find('/', end + 1))
			open.insert(name.substr(0, end));
		const auto tree = Tree();
		const auto shown = std::find_if(tree.begin(), tree.end(), [&](const DemoRow& row) { return row.file && row.path == name; });
		return shown == tree.end() ? -1 : static_cast<int>(shown - tree.begin());
	}

	MenuPart& DemoPart()
	{
		static Part part;
		return part;
	}
}
