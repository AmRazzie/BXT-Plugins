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

		// In the same order as auto_switch::When.
		const std::vector<std::string> NEXT_COMES = {
			"Never", "After some seconds", "After it first sees you", "When it doesn't see you", "At the end of its path"
		};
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
				std::vector<Row> rows;
				AddPart(rows, "View", {
					{ "Field of view", cvars.fov, MIN_FOV, MAX_FOV, 1 },
					{ "Position", nullptr, 0, 0, 1, { "Free", "Locked" }, placed->locked, [](int) { return RunCommand(LockCommand); } },
					BelongsRow(placed->belongs),
				});
				AddPart(rows, "Following", {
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
				});
				AddPart(rows, "Stopping", {
					Switch("Starts", cvars.follow_wait, "Right away", "When it sees it"),
					StopRow("Out of view", cvars.follow_stop),
					{ "Seconds until then", cvars.follow_stop_time, 0, 10, 0.25f },
				});
				AddPart(rows, SWITCHING_PART, Switching(*placed));
				return rows;
			}

			std::vector<Row> Options() override
			{
				const std::vector<std::string> corners = { "topleft", "topright", "bottomleft", "bottomright" };
				const auto corner = std::find(corners.begin(), corners.end(), LowerText(cvars.position));
				std::vector<Row> rows;
				AddPart(rows, "Picture", {
					Switch("Show the picture", cvars.show),
					{ "Picture size", cvars.size, 0.05f, 1, 0.05f },
					{ "Picture position", cvars.position, 0, 0, 1, corners, corner == corners.end() ? 0 : static_cast<int>(corner - corners.begin()),
						[corners](int value) {
							api->cvar_set(plugin, cvars.position, corners[value].c_str());
							return std::string();
						} },
				});
				Row cones{ "Cameras in the level", cvars.cones, 0, 0, 1, { "Hidden", "The selected one", "All" }, static_cast<int>(Number(cvars.cones, 0, 2)), [](int value) {
					SetNumber(cvars.cones, static_cast<float>(value));
					return std::string();
				} };
				cones.help = "Shows where your cameras are and what they see. The selected one is orange. Videos that you record never have this.";
				Row views{ "Videos show", cvars.record_view, 0, 0, 1, { "The camera", "The main view", "Both, in two videos" }, static_cast<int>(Number(cvars.record_view, 0, 2)),
					[](int value) {
						SetNumber(cvars.record_view, static_cast<float>(value));
						return std::string();
					} };
				views.help = "The main view has the camera's picture in the corner like on the screen. With both, each one has the full size and that picture isn't in it. "
					"Cones and lines are hidden while the main view is recorded.";
				auto record_hud = Switch("HUD in the main view", cvars.record_hud, "Left out", "Recorded");
				record_hud.help = "The menus of this plugin are never in a video.";
				const bool has_sound = camera::Enabled(cvars.record_sound);
				Row sounds{ "Sounds in videos", cvars.record_sound, 0, 0, 1, { "None", "From the camera", "From the player", "Each view its own" },
					has_sound ? 1 + static_cast<int>(Number(cvars.record_sound_from, 0, 2)) : 0, [](int value) {
						SetNumber(cvars.record_sound, value ? 1.0f : 0.0f);
						if (value)
							SetNumber(cvars.record_sound_from, static_cast<float>(value - 1));
						return std::string();
					} };
				sounds.help = "What is heard where the camera is, or where the player is. Only the player hears the voice of the suit. "
					"With their own, a video of the camera has its sounds, and one of the main view has yours.";
				auto sound_file = Switch("Sound is", cvars.record_sound_file, "In the video", "A WAV file next to it");
				sound_file.help = "Files are called like the map or the demo, and then camera or player. If each view has its own sounds, there's always a WAV file from "
					"the camera and one from the player, also with only one video.";
				AddPart(rows, "Recording", { views, record_hud, sounds, sound_file });
				auto cones_long = Switch("Cones end", cvars.cones_long, "After a short way", "At the walls");
				cones_long.help = "At the walls, the lines go around the whole area that a camera sees. Doors and other moving things don't stop them.";
				auto ray = Switch("Line from the middle", cvars.ray, "Hidden", "Shown");
				ray.help = "A line from the middle of each shown camera to the wall that it points at, with a small cross at its end.";
				AddPart(rows, "View and control", {
					cones,
					cones_long,
					ray,
					Switch("Show yourself", cvars.player),
					Switch("Crosshair", cvars.crosshair, "In the middle", "Where you aim"),
					{ "Flying speed", cvars.speed, MIN_SPEED, 10, 0.1f },
					Switch("Mouse turns", cvars.orbit_player, "Only the camera", "You when you move"),
				});
				return rows;
			}

			std::vector<Row> Defaults() override
			{
				using auto_switch::When;
				std::vector<Row> rows;
				AddPart(rows, "View", {
					{ "Belongs to", cvars.default_belongs, 0, 0, 1, { "The map", "The demo", "The folder" },
						static_cast<int>(std::find(BELONGS.begin(), BELONGS.end(), LowerText(cvars.default_belongs)) - BELONGS.begin()) % 3, [](int value) {
							api->cvar_set(plugin, cvars.default_belongs, BELONGS[value].c_str());
							return std::string();
						} },
				});
				AddPart(rows, "Following", {
					{ "Distance", cvars.default_distance, 0, 1000, 5 },
					{ "Height", cvars.default_height, -200, 400, 5 },
					Switch("After turning", cvars.default_keep_angle, "Goes back", "Keeps the angle"),
					{ "Smoothness", cvars.default_smooth, 0, 2, 0.05f },
					{ "Steady in jumps", cvars.default_steady, 0, 1, 0.1f },
					Switch("Up and down", cvars.default_level, "Moves and turns", "Stays level"),
				});
				AddPart(rows, "Stopping", {
					Switch("Starts", cvars.default_wait, "Right away", "When it sees it"),
					StopRow("Out of view", cvars.default_stop),
					{ "Seconds until then", cvars.default_stop_time, 0, 10, 0.25f },
				});
				const auto when = static_cast<When>(static_cast<int>(Number(cvars.default_auto_when, 0, static_cast<float>(NEXT_COMES.size() - 1))));
				std::vector<Row> switching = {
					{ "The next one comes", cvars.default_auto_when, 0, 0, 1, NEXT_COMES, static_cast<int>(when), [](int value) {
						SetNumber(cvars.default_auto_when, static_cast<float>(value));
						return std::string();
					} },
				};
				if (when == When::TIME || when == When::SEEN)
					switching.push_back({ "Seconds", cvars.default_auto_seconds, 0.5f, 60, 0.5f });
				if (when == When::VIEW)
					switching.push_back({ "Seconds out of view", cvars.default_auto_lost, 0, 10, 0.25f });
				if (when != When::NEVER)
					switching.push_back(Switch("The next one is", cvars.default_auto_random, "Next in the list", "Any other one"));
				switching.push_back({ "Glide seconds", cvars.default_select_time, 0, 10, 0.25f });
				AddPart(rows, SWITCHING_PART, switching);
				for (auto& row : rows)
					row.help = "New cameras start with these default settings. The cameras that you already have stay as they are.";
				return rows;
			}

			std::vector<Row> Kinds() override
			{
				std::vector<Row> rows;
				for (const auto& kind : camera::Kinds())
					rows.push_back({ kind.name, nullptr, 0, 0, 1, { kind.text }, 0,
						[name = kind.name](int) { return RunCommand(AddKindCommand, { name.c_str() }); } });
				return rows;
			}

			// When the next camera gets selected.
			std::vector<Row> Switching(const PlacedCamera& camera)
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
				const auto when = static_cast<When>(camera.settings.auto_when);
				add({ "The next one comes", cvars.auto_when, 0, 0, 1, NEXT_COMES,
					static_cast<int>(when), [](int value) {
						SetNumber(cvars.auto_when, static_cast<float>(value));
						UpdateSettings();
						return std::string();
					} }, WhenHelp(camera));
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
				add({ "Default settings", nullptr, 0, 0, 1, { "Use for this camera" }, 0, [this](int) {
					const auto placed = Selected();
					return placed ? UseDefaults(*placed, true) : std::string();
				} }, "Gives this camera the default settings for switching. They are in the options.");
				add({ "New cameras", nullptr, 0, 0, 1, { "Switch like this one" }, 0, [this](int) {
					const auto placed = Selected();
					return placed ? MakeDefaults(*placed, true) : std::string();
				} }, "The settings for switching of this camera become the default settings.");
				if (game->PlayingDemo())
					add({ "At this moment", nullptr, 0, 0, 1, { "Switch to this camera" }, 0, [](int) { return RunCommand(MomentCommand); } },
						"From now on, this camera always gets selected at this time of the demo.");
				for (const auto moment : camera.moments)
					add({ "At " + MomentText(moment), nullptr, 0, 0, 1, { "Remove this moment" }, 0, [moment](int) {
						if (const auto placed = Selected())
							RemoveMoment(*placed, moment, 0);
						return std::string();
					} }, "At this time of a demo, this camera gets selected.");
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
					"The tab \"Path\" is for making its path. Without one, this camera stays.",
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
				case MenuAction::FREECAM:
				case MenuAction::ADD:
				case MenuAction::PLACE:
				case MenuAction::LOAD_ALL:
				case MenuAction::PICTURE:
				case MenuAction::HIDE_HUD:
					return true;
				case MenuAction::RECORD:
					return Selected() || recording->Active();
				case MenuAction::TURN:
					return Selected() && Selected()->follow.mode == Follow::Mode::BEHIND;
				case MenuAction::SAVE_ALL:
					return Selected() || !unused_cameras.empty() || !removed_cameras.empty();
				default:
					return Selected() != nullptr;
				}
			}

			std::string Text(MenuAction action) override
			{
				const auto placed = Selected();
				const bool flies = control::enabled && (MenuSharesKeys() || !MenuOpen());
				if (action == MenuAction::FREECAM && flies && freecam::camera)
					return "Stop freecam";
				if (action == MenuAction::CONTROL && flies && !freecam::camera)
					return "Stop control";
				if (action == MenuAction::RECORD && recording->Active())
					return "Stop video";
				if (action == MenuAction::TURN && placed && placed->orbit.on)
					return "Stop turning";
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
				case MenuAction::FREECAM:
				case MenuAction::CONTROL: {
					const bool free = action == MenuAction::FREECAM;
					const auto command = free ? freecam::Command : ControlCommand;
					if (MenuSharesKeys())
						return RunCommand(command);
					// It can already be on from before the menu was opened.
					const auto text = control::enabled && freecam::Flies() == free ? "" : RunCommand(command);
					if (control::enabled)
						CloseMenu();
					return text;
				}
				case MenuAction::TURN: {
					const auto text = RunCommand(OrbitCommand);
					if (placed && placed->orbit.on && !MenuSharesKeys())
						CloseMenu();
					return text;
				}
				case MenuAction::SWITCH: return RunCommand(SwitchCommand);
				case MenuAction::NEXT: return RunCommand(NextCommand);
				case MenuAction::MOMENT: return RunCommand(auto_switch::MomentCommand);
				case MenuAction::LOCK: return RunCommand(LockCommand);
				case MenuAction::PICTURE:
					SetNumber(cvars.show, camera::Enabled(cvars.show) ? 0.0f : 1.0f);
					return "";
				case MenuAction::HIDE_HUD: return RunCommand(HudCommand);
				case MenuAction::SAVE_ALL: return RunCommand(SaveAllCommand);
				case MenuAction::LOAD_ALL: return RunCommand(LoadAllCommand);
				case MenuAction::RECORD: return RunCommand(RecordCommand);
				case MenuAction::REMOVE: return RunCommand(RemoveCommand);
				case MenuAction::DEFAULTS: return placed ? UseDefaults(*placed, false) : "";
				case MenuAction::MAKE_DEFAULT: return placed ? MakeDefaults(*placed, false) : "";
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
