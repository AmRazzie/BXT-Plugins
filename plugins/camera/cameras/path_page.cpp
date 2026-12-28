// The tab for the path of a camera in the menu.

#include "pages.hpp"

#include "scene.hpp"

namespace camera
{
	namespace
	{
		class Part : public MenuPart
		{
		public:
			std::vector<Row> Main() override
			{
				std::vector<Row> rows;
				const auto add = [&](Row row, const std::string& help) {
					row.help = help;
					rows.push_back(row);
				};
				const auto placed = Selected();
				if (!placed)
					return rows;
				if (placed->follow.mode == Follow::Mode::BEHIND) {
					add({ "This camera", nullptr, 0, 0, 1, { "Stop following" }, 0, [](int) { return RunCommand(FollowCommand, { "off" }); } },
						"It moves behind something, so it can't move along a campath.");
					return rows;
				}
				using auto_switch::When;
				const auto& path = placed->path;
				const auto& points = path.points;
				if (points.empty())
					add({ "Points", nullptr, 0, 0, 1, { "None yet" }, 0, [](int) { return RunCommand(path::AddCommand); } },
						"Fly the camera to a place and press \"New point\". In a demo, a point also keeps the time of the demo.");
				const bool with_demo = path.demo && game->PlayingDemo();
				if (!with_demo) {
					add(Switch("It starts", cvars.path_start, "Only with \"Play campath\"", "When it's selected"),
						"When the camera starts to move along its campath. The game starts it too when a level loads.");
				}
				const bool next = static_cast<When>(placed->settings.auto_when) == When::PATH;
				std::vector<std::string> ends = { "Stays there", "Next camera comes" };
				if (!with_demo)
					ends.push_back("Starts again");
				add({ "At the end", nullptr, 0, 0, 1, ends, next ? 1 : !with_demo && placed->settings.path_repeat != 0 ? 2 : 0, [next](int value) {
					if (value == 1 || next)
						SetNumber(cvars.auto_when, static_cast<float>(value == 1 ? When::PATH : When::NEVER));
					SetNumber(cvars.path_repeat, value == 2 ? 1.0f : 0.0f);
					UpdateSettings();
					return std::string();
				} }, with_demo ? "What happens at the last point." : "If the last point is where the first one is, it goes around without stopping there.");
				if (!with_demo) {
					add({ "Speed", cvars.path_speed, 0.1f, 5, 0.1f }, "For the whole campath, with 1 as normal.");
					if (!path.demo)
						add({ "New point after", cvars.path_seconds, 0.5f, 30, 0.5f }, "How many seconds a new point comes after the last one.");
				}
				if (points.empty())
					return rows;
				const auto current = path.current;
				const auto number = std::to_string(current + 1);
				if (!path.demo && current > 0) {
					Row seconds{ "Seconds to point " + number, nullptr, 0.1f, 30, 0.1f };
					seconds.number = static_cast<float>(points[current].time - points[current - 1].time);
					seconds.set_number = [number](float value) {
						RunCommand(path::TimeCommand, { number.c_str(), std::to_string(value).c_str() });
						return std::string();
					};
					add(seconds, "How long the camera takes from the point before it. The points after it move with it.");
				}
				for (size_t i = 0; i < points.size(); ++i)
					add({ (i == current ? "> Point " : "Point ") + std::to_string(i + 1), nullptr, 0, 0, 1, { path::PointText(path, i) }, 0,
						[i](int) { return RunCommand(path::GoCommand, { std::to_string(i + 1).c_str() }); } },
						path.demo ? "Goes to this point, and to its time if the demo plays." : "Goes to this point.");
				return rows;
			}

			std::vector<Row> Options() override
			{
				auto line = Switch("Line in the level", cvars.path_show, "Hidden", "Shown");
				line.help = "Shows the campath of the selected camera. The green point is the one that you added or went to last.";
				auto picture = Switch("Lines in the picture", cvars.path_show_in_picture, "Hidden", "Shown");
				picture.help = "The campath and the cones of other cameras in the camera's picture. Videos that you record never have them.";
				picture.show = Show::ALL;
				return { line, picture };
			}

			bool Enabled(MenuAction action) override
			{
				const auto placed = Selected();
				if (!placed)
					return false;
				switch (action) {
				case MenuAction::PATH_SET:
				case MenuAction::PATH_REMOVE:
				case MenuAction::PATH_CLEAR:
					return !placed->path.points.empty();
				case MenuAction::PATH_PLAY:
					return placed->path.points.size() > 1;
				default:
					return true;
				}
			}

			std::string Text(MenuAction action) override
			{
				const auto placed = Selected();
				if (action == MenuAction::PATH_PLAY && placed && path::Moves(*placed))
					return "Stop campath";
				if (action == MenuAction::PATH_SET && placed && !placed->path.points.empty())
					return "Move point " + std::to_string(placed->path.current + 1);
				return "";
			}

			std::string Run(MenuAction action) override
			{
				const auto placed = Selected();
				if (!placed)
					return "";
				switch (action) {
				case MenuAction::PATH_ADD: return RunCommand(path::AddCommand);
				case MenuAction::PATH_SET: return RunCommand(path::SetCommand, { std::to_string(placed->path.current + 1).c_str() });
				case MenuAction::PATH_REMOVE: return RunCommand(path::RemoveCommand);
				case MenuAction::PATH_PLAY: return RunCommand(path::Moves(*placed) ? path::StopCommand : path::PlayCommand);
				case MenuAction::PATH_CLEAR: return RunCommand(path::ClearCommand);
				default: return "";
				}
			}
		};
	}

	MenuPart& PathPart()
	{
		static Part part;
		return part;
	}
}
