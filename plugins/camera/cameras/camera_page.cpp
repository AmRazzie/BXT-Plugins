// The tab for cameras in the menu.

#include "pages.hpp"

#include <cctype>
#include <utility>

#include "game_menu.hpp"
#include "hud.hpp"
#include "record.hpp"
#include "scene.hpp"

namespace camera
{
	namespace
	{
		// Also chosen while the camera doesn't follow anything.
		Follow::Mode follow_mode = Follow::Mode::LOOK;
		int follow_camera = 0; // The camera that it's for.

		std::string SetFollow(int target)
		{
			const auto how = follow_mode == Follow::Mode::BEHIND ? "behind" : "look";
			if (target == 0)
				return RunCommand(FollowCommand, { "off" });
			if (target == 1)
				return RunCommand(FollowCommand, { "player", how });
			return RunCommand(FollowCommand, { "aim", how });
		}

		std::string SetFollowMode(int value)
		{
			const auto placed = Selected();
			if (value && placed && placed->locked)
				return "This camera is locked, so it can only look at something.";
			follow_mode = value ? Follow::Mode::BEHIND : Follow::Mode::LOOK;
			if (placed && placed->follow.mode != Follow::Mode::OFF) {
				placed->Restart();
				auto follow = placed->follow;
				follow.mode = follow_mode;
				placed->SetFollow(follow);
				follower.Reset();
			}
			return "";
		}

		// "models/zombie.mdl" is "zombie".
		std::string ModelText(const std::string& model)
		{
			const auto start = model.rfind('/') + 1, end = model.rfind(".mdl");
			return end == std::string::npos ? model : model.substr(start, end - start);
		}

		const std::vector<std::string> BELONGS = { "map", "demo", "folder" };

		Row BelongsRow(const Belongs& belongs)
		{
			const auto folder = belongs.to == Belongs::To::FOLDER ? belongs : BelongsNow(Belongs::To::FOLDER);
			const auto text = folder.to == Belongs::To::FOLDER ? BelongsText(folder) : "the folder";
			return { "Belongs to", nullptr, 0, 0, 1, { "The map", "The demo", char(std::toupper(text[0])) + text.substr(1) },
				static_cast<int>(belongs.to), [](int value) { return RunCommand(BelongsCommand, { BELONGS[value].c_str() }); } };
		}

		Row StopRow(const char* name, bxt_cvar* cvar)
		{
			const int value = static_cast<int>(Number(cvar, FollowSettings::KEEP, FollowSettings::RETURN));
			return { name, cvar, 0, 0, 1, { "Keeps following", "Stays there", "Goes back" }, value, [cvar](int value) {
				SetNumber(cvar, static_cast<float>(value));
				UpdateSettings();
				return std::string();
			} };
		}

		class Part : public MenuPart
		{
		public:
			std::vector<Row> Main() override
			{
				const auto placed = Selected();
				if (!placed)
					return {};
				const auto& follow = placed->follow;
				const bool follows = follow.mode != Follow::Mode::OFF;
				// A camera shouldn't move away only because another one did.
				if (follows || std::exchange(follow_camera, placed->id) != placed->id)
					follow_mode = follows ? follow.mode : Follow::Mode::LOOK;
				follow_camera = placed->id;

				std::vector<std::string> targets = { "Nothing", "You" };
				Target target;
				const int entity = follow.entity ? follow.entity : FindAimed(Aim(*placed));
				if (follow.entity)
					targets.push_back("Entity " + std::to_string(entity) + ", " + ModelText(follow.model));
				else if (entity && game->FindTarget(entity, target))
					targets.push_back("Entity " + std::to_string(entity) + ", " + ModelText(target.model));
				return {
					{ "Field of view", cvars.fov, MIN_FOV, MAX_FOV, 1 },
					{ "Position", nullptr, 0, 0, 1, { "Free", "Locked" }, placed->locked, [](int) { return RunCommand(LockCommand); } },
					BelongsRow(placed->belongs),
					{ "Follows", nullptr, 0, 0, 1, targets, !follows ? 0 : follow.entity ? 2 : 1, SetFollow },
					{ "How", nullptr, 0, 0, 1, { "Looks at it", "Moves behind it" }, follow_mode == Follow::Mode::BEHIND, SetFollowMode },
					{ "Distance", cvars.follow_distance, 0, 1000, 5 },
					{ "Height", cvars.follow_height, -200, 400, 5 },
					{ "Angle sideways", cvars.follow_side, -180, 180, 5 },
					{ "Angle up, down", cvars.follow_tilt, -89, 89, 5 },
					Switch("After turning", cvars.follow_keep_angle, "Goes back", "Keeps the angle"),
					{ "Smoothness", cvars.follow_smooth, 0, 2, 0.05f },
					{ "Steady in jumps", cvars.follow_steady, 0, 1, 0.1f },
					Switch("Up and down", cvars.follow_level, "Moves and turns", "Stays level"),
					Switch("Starts", cvars.follow_wait, "Right away", "When it sees it"),
					StopRow("Out of view", cvars.follow_stop),
					{ "Seconds until then", cvars.follow_stop_time, 0, 10, 0.25f },
				};
			}

			std::vector<Row> Options() override
			{
				const std::vector<std::string> corners = { "topleft", "topright", "bottomleft", "bottomright" };
				const auto corner = std::find(corners.begin(), corners.end(), LowerText(cvars.position));
				return {
					Switch("Show the picture", cvars.show),
					{ "Picture size", cvars.size, 0.05f, 1, 0.05f },
					{ "Picture position", cvars.position, 0, 0, 1, corners, corner == corners.end() ? 0 : static_cast<int>(corner - corners.begin()),
						[corners](int value) {
							api->cvar_set(plugin, cvars.position, corners[value].c_str());
							return std::string();
						} },
					Switch("Show yourself", cvars.player),
					Switch("Crosshair", cvars.crosshair, "In the middle", "Where you aim"),
					{ "Flying speed", cvars.speed, MIN_SPEED, 10, 0.1f },
					{ "New cameras are for", cvars.default_belongs, 0, 0, 1, { "The map", "The demo", "The folder" },
						static_cast<int>(std::find(BELONGS.begin(), BELONGS.end(), LowerText(cvars.default_belongs)) - BELONGS.begin()) % 3, [](int value) {
							api->cvar_set(plugin, cvars.default_belongs, BELONGS[value].c_str());
							return std::string();
						} },
					Switch("Mouse turns", cvars.orbit_player, "Only the camera", "You when you move"),
					{ "Default distance", cvars.default_distance, 0, 1000, 5 },
					{ "Default height", cvars.default_height, -200, 400, 5 },
					Switch("Default after turn", cvars.default_keep_angle, "Goes back", "Keeps the angle"),
					{ "Default smoothness", cvars.default_smooth, 0, 2, 0.05f },
					{ "Default steadiness", cvars.default_steady, 0, 1, 0.1f },
					Switch("Default up, down", cvars.default_level, "Moves and turns", "Stays level"),
					Switch("Default start", cvars.default_wait, "Right away", "When it sees it"),
					StopRow("Default out of view", cvars.default_stop),
					{ "Default seconds", cvars.default_stop_time, 0, 10, 0.25f },
					MenuPositionRow(),
				};
			}

			std::vector<Row> Kinds() override
			{
				std::vector<Row> rows;
				for (const auto& kind : camera::Kinds())
					rows.push_back({ kind.name, nullptr, 0, 0, 1, { kind.text }, 0,
						[name = kind.name](int) { return RunCommand(AddKindCommand, { name.c_str() }); } });
				return rows;
			}

			std::vector<Row> Auto() override
			{
				using namespace auto_switch;
				std::vector<Row> rows;
				const auto add = [&](Row row, const std::string& help) {
					row.help = help;
					rows.push_back(row);
				};
				auto on = Switch("All cameras", cvars.auto_on, "Stay until you choose", "Switch by themselves");
				on.value = On();
				add(on, "Turns switching on or off for every camera, also the moments of demos.");
				const auto placed = Selected();
				if (!placed)
					return rows;
				const auto when = static_cast<When>(placed->settings.auto_when);
				add({ "The next one comes", cvars.auto_when, 0, 0, 1, { "Never", "After some seconds", "After it first sees you", "When it doesn't see you", "At the end of its path" },
					static_cast<int>(when), [](int value) {
						SetNumber(cvars.auto_when, static_cast<float>(value));
						UpdateSettings();
						return std::string();
					} }, WhenHelp(*placed));
				// Only the ones that this camera uses.
				if (when == When::TIME)
					add({ "Seconds", cvars.auto_seconds, 0.5f, 60, 0.5f }, "How long this camera stays.");
				if (when == When::SEEN)
					add({ "Seconds", cvars.auto_seconds, 0.5f, 60, 0.5f }, "How long this camera stays after you first come into its view. Until then it waits for you.");
				if (when == When::VIEW)
					add({ "Seconds out of view", cvars.auto_lost, 0, 10, 0.25f }, "How long you have to be out of its view. One that moves behind you stays at least that long.");
				if (when != When::NEVER)
					add(Switch("The next one is", cvars.auto_random, "Next in the list", "Any other one"),
						when == When::VIEW ? "\"Next in the list\" is the nearest camera that sees you here, and \"Any other one\" is any camera that does."
							: "Which camera comes after this one.");
				add(Switch("Other cameras", cvars.auto_use, "Skip this one", "Can switch to this"),
					"Whether this camera can come after another one. You can always select it yourself.");
				add({ "Glide seconds", cvars.select_time, 0, 10, 0.25f }, "How long the view takes to move to this camera. With 0 it's a cut.");
				add({ "These settings", nullptr, 0, 0, 1, { "Use for all cameras" }, 0, [](int) { return RunCommand(CopyCommand); } },
					"Copies the settings for switching to all other cameras on this map, but not whether they are skipped.");
				for (const auto moment : placed->moments)
					add({ "At " + MomentText(moment), nullptr, 0, 0, 1, { "Remove this moment" }, 0, [moment](int) {
						if (const auto placed = Selected())
							RemoveMoment(*placed, moment, 0);
						return std::string();
					} }, "At this time of a demo, this camera gets selected.");
				return rows;
			}

			std::vector<Row> Path() override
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
						"It moves behind something, so it can't move along a path.");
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
					add(Switch("It starts", cvars.path_start, "Only with \"Play path\"", "When it's selected"),
						"When the camera starts to move along its path. The game starts it too when a level loads.");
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
					add({ "Speed", cvars.path_speed, 0.1f, 5, 0.1f }, "For the whole path, with 1 as normal.");
					if (!path.demo)
						add({ "New point after", cvars.path_seconds, 0.5f, 30, 0.5f }, "How many seconds a new point comes after the last one.");
				}
				add(Switch("Line in the level", cvars.path_show, "Hidden", "Shown"),
					"Only you see it, and not the camera. The green point is the one that you added or went to last.");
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
				add({ "Move point " + number, nullptr, 0, 0, 1, { "To where the camera is" }, 0, [number](int) { return RunCommand(path::SetCommand, { number.c_str() }); } },
					"Its time stays the same. Click another point below to change that one.");
				for (size_t i = 0; i < points.size(); ++i)
					add({ (i == current ? "> Point " : "Point ") + std::to_string(i + 1), nullptr, 0, 0, 1, { path::PointText(path, i) }, 0,
						[i](int) { return RunCommand(path::GoCommand, { std::to_string(i + 1).c_str() }); } },
						path.demo ? "Goes to this point, and to its time if the demo plays." : "Goes to this point.");
				return rows;
			}

			static std::string WhenHelp(const PlacedCamera& camera)
			{
				using auto_switch::When;
				static const char* const HELP[] = {
					"Stays until you choose another camera, or until a moment of the demo.",
					"The time starts when this camera gets selected.",
					"The time starts when you first come into its view.",
					"Changes when you leave its view, to the nearest camera that sees you.",
					"The page \"Path\" is for making its path. Without one, this camera stays.",
				};
				const std::string text = HELP[static_cast<int>(camera.settings.auto_when)];
				if (static_cast<When>(camera.settings.auto_when) == When::NEVER)
					return text;
				// New cameras never switch, so it's easy to miss.
				for (const auto& other : cameras[Map()].All())
					if (other.settings.auto_use != 0 && static_cast<When>(other.settings.auto_when) == When::NEVER)
						return text + " It stops at \"" + other.name + "\", which is set to \"Never\".";
				return text + " This waits while you use the menu.";
			}

			// The ones for following or for switching.
			std::string UseDefaults(PlacedCamera& camera, bool switching)
			{
				const auto defaults = DefaultSettings();
				for (const auto& setting : follow_settings)
					if (setting.switching == switching && !setting.path)
						camera.settings.*setting.value = defaults.*setting.value;
				ShowSettings();
				return std::string("The camera has the default settings for ") + (switching ? "switching" : "following") + " now.";
			}

			std::string MakeDefaults(const PlacedCamera& camera, bool switching)
			{
				for (const auto& setting : follow_settings)
					if (setting.standard && setting.switching == switching)
						SetNumber(*setting.standard, camera.settings.*setting.value);
				return std::string("New cameras get these settings for ") + (switching ? "switching" : "following") + " now.";
			}

			bool Enabled(MenuAction action) override
			{
				switch (action) {
				case MenuAction::ADD:
				case MenuAction::PLACE:
				case MenuAction::LOAD_ALL:
				case MenuAction::PICTURE:
				case MenuAction::HIDE_HUD:
					return true;
				case MenuAction::RECORD:
					return Selected() || recording->Active();
				case MenuAction::SAVE_ALL:
					return Selected() || !unused_cameras.empty() || !removed_cameras.empty();
				case MenuAction::PATH_REMOVE:
					return Selected() && !Selected()->path.points.empty();
				case MenuAction::PATH_PLAY:
					return Selected() && Selected()->path.points.size() > 1;
				default:
					return Selected() != nullptr;
				}
			}

			std::string Text(MenuAction action) override
			{
				const auto placed = Selected();
				if (action == MenuAction::RECORD && recording->Active())
					return "Stop video";
				if (action == MenuAction::TURN && placed && placed->orbit.on)
					return "Stop turning";
				if (action == MenuAction::PATH_PLAY && placed && path::Moves(*placed))
					return "Stop path";
				if (action == MenuAction::PICTURE && !camera::Enabled(cvars.show))
					return "Show picture";
				if (action == MenuAction::HIDE_HUD && camera::Enabled(cvars.hide_hud))
					return "Show HUD";
				if (action == MenuAction::LOCK && placed && placed->locked)
					return "Unlock camera";
				return "";
			}

			std::string Run(MenuAction action) override
			{
				const auto placed = Selected();
				switch (action) {
				case MenuAction::PLACE: return RunCommand(PlaceCommand);
				case MenuAction::CONTROL: {
					// It can already be on from before the menu was opened.
					const auto text = control::enabled ? "" : RunCommand(ControlCommand);
					if (control::enabled)
						CloseMenu();
					return text;
				}
				case MenuAction::TURN: {
					const auto text = RunCommand(OrbitCommand);
					if (placed && placed->orbit.on)
						CloseMenu();
					return text;
				}
				case MenuAction::SWITCH: return RunCommand(SwitchCommand);
				case MenuAction::NEXT: return RunCommand(NextCommand);
				case MenuAction::MOMENT: return RunCommand(auto_switch::MomentCommand);
				case MenuAction::PATH_ADD: return RunCommand(path::AddCommand);
				case MenuAction::PATH_PLAY: return RunCommand(placed && path::Moves(*placed) ? path::StopCommand : path::PlayCommand);
				case MenuAction::PATH_REMOVE: return RunCommand(path::RemoveCommand);
				case MenuAction::LOCK: return RunCommand(LockCommand);
				case MenuAction::PICTURE:
					SetNumber(cvars.show, camera::Enabled(cvars.show) ? 0.0f : 1.0f);
					return "";
				case MenuAction::HIDE_HUD: return RunCommand(HudCommand);
				case MenuAction::SAVE_ALL: return RunCommand(SaveAllCommand);
				case MenuAction::LOAD_ALL: return RunCommand(LoadAllCommand);
				case MenuAction::RECORD: return RunCommand(RecordCommand);
				case MenuAction::REMOVE: return RunCommand(RemoveCommand);
				case MenuAction::DEFAULTS:
				case MenuAction::AUTO_DEFAULTS:
					return placed ? UseDefaults(*placed, action == MenuAction::AUTO_DEFAULTS) : "";
				case MenuAction::MAKE_DEFAULT:
				case MenuAction::AUTO_MAKE_DEFAULT:
					return placed ? MakeDefaults(*placed, action == MenuAction::AUTO_MAKE_DEFAULT) : "";
				default: return "";
				}
			}
		};
	}

	MenuPart& CameraPart()
	{
		static Part part;
		return part;
	}
}
