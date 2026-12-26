// The tab for demos in the menu.

#include "pages.hpp"

#include <ctime>
#include <set>
#include <utility>

#include "demo.hpp"
#include "demos.hpp"
#include "saved.hpp"
#include "times.hpp"

namespace camera
{
	namespace
	{
		// A click shouldn't end the game or another demo by accident, so it needs two.
		std::string PlayDemo(const std::string& name)
		{
			static std::string asked;
			static double asked_at = -100;
			constexpr double ASK_SECONDS = 5;
			if (asked != name || Now() - asked_at > ASK_SECONDS) {
				asked = name;
				asked_at = Now();
				return "Click again to play \"" + name + "\"." + (game->PlayingDemo() ? "" : " This ends the game that you play now.");
			}
			asked.clear();
			demo::Play(name);
			return "Starting the demo \"" + name + "\".";
		}

		Row SortRow()
		{
			// Two for each column.
			const std::vector<std::string> values = { "Name, A to Z", "Name, Z to A", "First map, A to Z", "First map, Z to A",
				"Longest first", "Shortest first", "Newest first", "Oldest first" };
			const auto order = ReadOrder(camera::Text(cvars.demo_sort));
			return { "Sort demos", nullptr, 0, 0, 1, values, order.column * 2 + order.reversed, [](int value) {
				api->cvar_set(plugin, cvars.demo_sort, OrderText({ static_cast<DemoOrder::Column>(value / 2), value % 2 == 1 }).c_str());
				return std::string();
			} };
		}

		class Part : public MenuPart
		{
		public:
			// The files are only read when the page is opened, and after recording one.
			std::vector<Row> Main() override
			{
				constexpr double CLOSED_SECONDS = 0.5;
				static std::vector<DemoFile> demos;
				static std::set<std::string> open = { demo::FOLDER };
				static double last = -100;
				static bool recorded = false;
				static std::string sorted;
				const double now = Now();
				const auto order = camera::Text(cvars.demo_sort);
				if (now - last > CLOSED_SECONDS || recorded != demo::Recording()) {
					demos = FindDemos(demo::GameFolder());
					sorted.clear();
				}
				if (sorted != order || sorted.empty())
					SortDemos(demos, ReadOrder(order));
				sorted = order;
				last = now;
				recorded = demo::Recording();

				std::vector<Row> rows;
				for (const auto& item : DemoTree(demos, open, ReadOrder(order).column == DemoOrder::NAME && ReadOrder(order).reversed)) {
					const std::string indent(item.depth * 4, ' ');
					const auto path = item.path;
					if (!item.file) {
						const bool is_open = open.count(path) != 0;
						Row row{ indent + (is_open ? "- " : "+ ") + item.name + "/", nullptr, 0, 0, 1, { "" }, 0, [path](int) {
							if (!open.erase(path))
								open.insert(path);
							return std::string();
						} };
						row.columns = { std::to_string(item.count) + (item.count == 1 ? " demo" : " demos") };
						row.folder = is_open ? Setting::Folder::OPEN : Setting::Folder::CLOSED;
						rows.push_back(std::move(row));
						continue;
					}
					const auto& file = *item.file;
					const bool plays = game->PlayingDemo() && SameName(demo::name, path);
					Row row{ indent + item.name, nullptr, 0, 0, 1, { "" }, 0, [path](int) { return PlayDemo(path); } };
					row.columns = { file.map, file.seconds > 0 ? TimeText(file.seconds) : "", plays ? "Playing" : DayText(file.Time(), std::time(nullptr)) };
					rows.push_back(std::move(row));
				}
				return rows;
			}

			std::vector<Row> Options() override
			{
				return {
					SortRow(),
					Switch("Record the whole level", cvars.demo_everything),
					{ "Back, forward seconds", cvars.demo_seconds, 1, 60, 1 },
					MenuPositionRow(),
				};
			}

			bool Enabled(MenuAction action) override
			{
				switch (action) {
				case MenuAction::RECORD_DEMO: return !game->PlayingDemo();
				case MenuAction::WHOLE_LEVEL: return true;
				default: return game->PlayingDemo();
				}
			}

			std::string Text(MenuAction action) override
			{
				const auto seconds = [] { return NumberText(demo::Seconds()) + " s"; };
				switch (action) {
				case MenuAction::DEMO_PAUSE: return !game->PlayingDemo() ? "" : demo::AtEnd() ? "Play again" : demo::Paused() ? "Resume" : "";
				case MenuAction::DEMO_BACK: return "Back " + seconds();
				case MenuAction::DEMO_FORWARD: return "Forward " + seconds();
				case MenuAction::RECORD_DEMO: return demo::Recording() ? "Stop demo" : "";
				case MenuAction::WHOLE_LEVEL: return camera::Enabled(cvars.demo_everything) ? "Whole level: On" : "Whole level: Off";
				default: return "";
				}
			}

			std::string Run(MenuAction action) override
			{
				switch (action) {
				case MenuAction::RECORD_DEMO: return RunCommand(demo::RecordCommand);
				case MenuAction::DEMO_BACK: return RunCommand(demo::BackCommand);
				case MenuAction::DEMO_PAUSE: return RunCommand(demo::PauseCommand);
				case MenuAction::DEMO_FORWARD: return RunCommand(demo::ForwardCommand);
				case MenuAction::WHOLE_LEVEL: {
					const bool on = !camera::Enabled(cvars.demo_everything);
					SetNumber(cvars.demo_everything, on);
					return on ? "Demos that you record have the whole level now." : "Demos that you record only have what's near you now.";
				}
				default: return "";
				}
			}
		};
	}

	MenuPart& DemoPart()
	{
		static Part part;
		return part;
	}
}
