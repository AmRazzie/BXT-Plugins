// The tab for cameras in the menu.

#include "pages.hpp"

#include <algorithm>
#include <utility>

#include "files.hpp"
#include "game_menu.hpp"
#include "hud.hpp"
#include "record.hpp"
#include "scene.hpp"
#include "undo.hpp"

namespace camera
{
	namespace
	{
		// Also chosen while the camera doesn't follow anything.
		Follow::Mode follow_mode = Follow::Mode::LOOK;
		int follow_camera = 0; // The camera that it's for.
		// The button for new cameras waits for the second click.
		int asked_camera = -1;
		double asked_at = 0;
		constexpr double ASK_SECONDS = 5;

		// This camera follows the next thing that the player aims at for a moment.
		int waiting_camera = 0, aimed_entity = 0;
		double aimed_at = 0;
		// The player chose to follow an entity with this one, but not which.
		int choosing_camera = 0;

		std::string SetFollow(int target)
		{
			waiting_camera = choosing_camera = 0;
			const auto how = follow_mode == Follow::Mode::BEHIND ? "behind" : "look";
			if (target == 0)
				return RunCommand(FollowCommand, { "off" });
			if (target == 1)
				return RunCommand(FollowCommand, { "player", how });
			if (target == 3)
				return RunCommand(FollowCommand, { "projectiles", how });
			const auto placed = Selected();
			if (!placed)
				return "";
			if (!placed->picked.entity) {
				placed->StopFollowing();
				choosing_camera = placed->id;
				return "It follows no entity yet. Choose one with \"Pick an entity\" or \"Aim at an entity\".";
			}
			// Also if it isn't there now. Then the camera waits for it.
			auto again = placed->picked;
			again.mode = follow_mode == Follow::Mode::BEHIND && !placed->locked ? Follow::Mode::BEHIND : Follow::Mode::LOOK;
			again.found = false;
			placed->SetFollow(again);
			follower.Reset();
			if (shown)
				glide.Start(*shown, Number(cvars.select_time, 0, 60));
			return "The camera " + FollowText(again) + ".";
		}

		std::string FollowAimed(int)
		{
			const auto placed = Selected();
			if (!placed)
				return "";
			waiting_camera = 0;
			if (FindAimed(Aim(*placed)))
				return RunCommand(FollowCommand, { "aim", follow_mode == Follow::Mode::BEHIND ? "behind" : "look" });
			return WaitForAim(*placed, follow_mode);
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

		// In the same order as auto_switch::When.
		const std::vector<std::string> NEXT_COMES = {
			"Never", "After some seconds", "After it first sees you", "When it doesn't see you", "At the end of its campath"
		};

		Row StopRow(const char* name, bxt_cvar* cvar)
		{
			const int value = static_cast<int>(Number(cvar, FollowSettings::KEEP, FollowSettings::RETURN));
			return { name, cvar, 0, 0, 1, { "Keeps following", "Stays there", "Goes back" }, value, [cvar](int value) {
				SetNumber(cvar, static_cast<float>(value));
				UpdateSettings();
				return std::string();
			} };
		}

		// The settings for following that a camera has, and that new ones start with.
		enum Following { DISTANCE, HEIGHT, SIDE, TILT, KEEP_ANGLE, SMOOTH, STEADY, LEVEL, STARTS, OUT_OF_VIEW, OUT_SECONDS };

		// "you", or what the camera follows instead.
		std::string FollowingHelp(Following setting, bool entity = false)
		{
			const std::string who = entity ? "the entity" : "you";
			switch (setting) {
			case DISTANCE: return "How far away the camera is. In the options, you can also choose a keybind for changing it with the mouse wheel.";
			case HEIGHT: return "How much higher than " + who + " the camera is. It looks down more if it's higher.";
			case SIDE: return "Moves the camera around " + who + ". With 90 it sees " + who + " from the side, and with 180 from the front.";
			case TILT: return "Moves the camera over " + who + ", or below with less than 0.";
			case KEEP_ANGLE: return "After you turned the camera with your mouse, it can move back behind " + who + " or stay at that angle.";
			case SMOOTH: return "How softly it moves after " + who + ". With 0 it moves exactly like " + who + ", and more makes it slower and calmer.";
			case STEADY: return "With 0 the camera jumps with " + who + ", and with 1 it stays at the same height during jumps.";
			case LEVEL: return "Locked keeps the height that the camera has now, and it doesn't look up or down anymore.";
			case STARTS: return "It can follow from the start, or stay still until " + who + (entity ? " first comes into its view." : " first come into its view.");
			case OUT_OF_VIEW: return "What the camera does when it can't see " + who + " anymore. It can also go back to where it started.";
			default: return "How long " + who + (entity ? " has" : " have") + " to be out of its view before the camera stops.";
			}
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
				if (follows)
					choosing_camera = 0;
				const bool waits = waiting_camera == placed->id, chooses = choosing_camera == placed->id;
				if (waits)
					targets.push_back("Aim at an entity now");
				else if (placed->picked.entity)
					targets.push_back("Entity " + std::to_string(placed->picked.entity) + ", " + ModelText(placed->picked.model));
				else
					targets.push_back("An entity, none picked yet");
				targets.push_back("Your projectiles");
				const bool projectiles = follow.what == Follow::What::PROJECTILES;
				std::vector<Row> rows;
				AddPart(rows, "View", {
					With({ "Field of view", cvars.fov, MIN_FOV, MAX_FOV, 1 }, "How much the camera sees, in degrees. A smaller one zooms in."),
				});
				// What does nothing with this camera now is only for the search.
				const bool behind = follows && follow_mode == Follow::Mode::BEHIND;
				const auto add_part = [&](const std::string& name, std::vector<std::pair<Following, Row>> some) {
					std::vector<Row> part;
					for (auto& row : some) {
						const bool only_behind = row.first <= KEEP_ANGLE;
						const bool simple = row.first == DISTANCE || row.first == HEIGHT || row.first == SMOOTH;
						const bool used = only_behind ? behind : follows && (row.first != OUT_SECONDS || Number(cvars.follow_stop, FollowSettings::KEEP, FollowSettings::RETURN) != FollowSettings::KEEP);
						const auto why = used ? "" : !follows ? " Now it does nothing, because the camera follows nothing."
							: only_behind ? " Now it does nothing, because the camera only looks." : " Now it does nothing, because the camera keeps following.";
						part.push_back(With(row.second, FollowingHelp(row.first, !follow.Player()) + why, !used ? Show::SEARCH : simple ? Show::SIMPLE : Show::ALL));
					}
					AddPart(rows, name, part);
				};
				AddPart(rows, "Following", {
					With({ "Follow", nullptr, 0, 0, 1, targets, waits || chooses ? 2 : !follows ? 0 : projectiles ? 3 : follow.entity ? 2 : 1, SetFollow },
						"Nothing, you, an entity, or what you shoot and throw. For an entity, it's the last one that you picked for this camera."),
					With({ "Follow style", nullptr, 0, 0, 1, { "Stays and watches", "Follows behind" }, follow_mode == Follow::Mode::BEHIND, SetFollowMode },
						"It can stay at its place and only turn, or move behind it like in a third person game.", follows ? Show::SIMPLE : Show::SEARCH),
					With({ "Pick an entity", nullptr, 0, 0, 1, { "With the mouse" }, 0, [](int) { return RunCommand(FollowCommand, { "pick", follow_mode == Follow::Mode::BEHIND ? "behind" : "look" }); } },
						"Closes the menu until you click what the camera should follow. Everything that you can pick has a frame, and the mouse wheel goes through all of them."),
					With({ "Aim at an entity", nullptr, 0, 0, 1, { "Follow what you aim at" }, 0, FollowAimed },
						"Follows the monster or other thing in the middle of your screen. If there is none, the camera waits until you aim at one."),
				});
				add_part("Following", {
					{ DISTANCE, { "Distance", cvars.follow_distance, 0, 1000, 5 } },
					{ HEIGHT, { "Height", cvars.follow_height, -200, 400, 5 } },
					{ SIDE, { "Turn left/right", cvars.follow_side, -180, 180, 5 } },
					{ TILT, { "Tilt up/down", cvars.follow_tilt, -89, 89, 5 } },
					{ KEEP_ANGLE, Switch("After you turn it", cvars.follow_keep_angle, "Goes back", "Keeps the angle") },
					{ SMOOTH, { "Smoothness", cvars.follow_smooth, 0, 2, 0.05f } },
					{ STEADY, { "Steady in jumps", cvars.follow_steady, 0, 1, 0.1f } },
					{ LEVEL, Switch("Up and down", cvars.follow_level, follow.Player() ? "Follows you" : "Follows entity", "Locked") },
				});
				add_part("Starting and stopping", {
					{ STARTS, Switch("Start following", cvars.follow_wait, "Immediately", follow.Player() ? "Once you're in view" : "Once it's in view") },
					{ OUT_OF_VIEW, StopRow("When out of view", cvars.follow_stop) },
					{ OUT_SECONDS, { "Wait before that (seconds)", cvars.follow_stop_time, 0, 10, 0.25f } },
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
					With(Switch("Show the picture", cvars.show), "The view of the selected camera, in a corner of your screen."),
					With({ "Camera view size", cvars.size, 0.05f, 1, 0.05f }, "How much of your screen the picture has. With 1 it covers everything."),
					With({ "Camera view corner", cvars.position, 0, 0, 1, { "Top left", "Top right", "Bottom left", "Bottom right" }, corner == corners.end() ? 0 : static_cast<int>(corner - corners.begin()),
						[corners](int value) {
							api->cvar_set(plugin, cvars.position, corners[value].c_str());
							return std::string();
						} }, "In which corner of your screen the picture is."),
				});
				AddPart(rows, "Camera grid", {
					With(Switch("Show several cameras", cvars.grid), "Splits your screen between the views of up to four cameras on this map. To select one, click its view. The button \"Camera grid\" does the same."),
					With(Switch("This camera in it", cvars.in_grid, "No", "Yes"), "Whether the grid shows the selected camera.", Show::ALL),
				});
				Row cones{ "Show cameras in the map", cvars.cones, 0, 0, 1, { "Hidden", "The selected one", "All" }, static_cast<int>(Number(cvars.cones, 0, 2)), [](int value) {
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
				auto record_hud = Switch("Record HUD", cvars.record_hud, "No", "Yes");
				record_hud.show = Show::ALL;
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
				auto sound_file = Switch("Save sound as", cvars.record_sound_file, "Part of the video", "A WAV file next to it");
				sound_file.show = Show::ALL;
				sound_file.help = "If there are more files than one video, they get their own folder. If each view has its own sounds, there's always a WAV file from "
					"the camera and one from the player, also with only one video.";
				std::vector<Row> recording = { views, record_hud, sounds, sound_file };
				for (auto& one : Quality()) {
					one.group = "Quality";
					recording.push_back(std::move(one));
				}
				AddPart(rows, "Recording", recording);
				auto cones_long = Switch("Cones end", cvars.cones_long, "After a short way", "At the walls");
				cones_long.show = Show::ALL;
				cones_long.help = "At the walls, the lines go around the whole area that a camera sees. Doors and other moving things don't stop them.";
				auto ray = Switch("Line from the middle", cvars.ray, "Hidden", "Shown");
				ray.show = Show::ALL;
				ray.help = "A line from the middle of each shown camera to the wall that it points at, with a small cross at its end.";
				AddPart(rows, "View and control", {
					cones,
					cones_long,
					ray,
					With(Switch("Plugin drawings", cvars.drawings), "Whether cameras and the freecam show what other plugins draw, such as hlinspect's boxes and texts.", Show::ALL),
					With(Switch("Show yourself", cvars.player), "Whether cameras show you in the level."),
					With(Switch("Crosshair", cvars.crosshair, "In the middle", "Where you aim"),
						"While a camera covers the whole screen, the crosshair can show where your shots really go.", Show::ALL),
					With({ "Flying speed", cvars.speed, MIN_SPEED, 10, 0.1f }, "How fast you fly a camera, with 1 as normal."),
					With(Switch("Mouse turns", cvars.orbit_player, "Only the camera", "You when you move"),
						"While your mouse turns a camera around you, you can turn to where it looks as soon as you move or shoot.", Show::ALL),
				});
				return rows;
			}

			// One of these texts for a variable.
			static Row Choice(const char* name, bxt_cvar* cvar, const std::vector<std::string>& texts, const std::vector<std::string>& values)
			{
				const auto now = std::find(values.begin(), values.end(), LowerText(cvar));
				return { name, cvar, 0, 0, 1, texts, now == values.end() ? 0 : static_cast<int>(now - values.begin()), [cvar, values](int value) {
					api->cvar_set(plugin, cvar, values[value].c_str());
					return std::string();
				} };
			}

			// How good videos look, and what makes them.
			static std::vector<Row> Quality()
			{
				std::vector<std::string> sizes = { "Like the game", "2160p (4K)", "1440p", "1080p", "720p", "480p" }, heights = { "0", "2160", "1440", "1080", "720", "480" };
				const auto height = std::to_string(static_cast<int>(Number(cvars.record_height, 0, 16384)));
				// The command can have any number.
				if (std::find(heights.begin(), heights.end(), height) == heights.end()) {
					sizes.push_back(height + "p");
					heights.push_back(height);
				}
				auto size = Choice("Video size", cvars.record_height, sizes, heights);
				size.value = static_cast<int>(std::find(heights.begin(), heights.end(), height) - heights.begin());
				const bool constant = Number(cvars.record_quality, 0, 100) >= 1;
				Row kind{ "Quality is set by", cvars.record_quality, 0, 0, 1, { "Bitrate", "Picture quality" }, constant, [](int value) {
					constexpr float GOOD = 75;
					SetNumber(cvars.record_quality, value ? GOOD : 0.0f);
					return std::string();
				} };
				std::vector<Row> rows = {
					With(size, "The height of videos. A video never gets bigger than the game's window."),
					With({ "Frames per second", cvars.record_fps, 10, 240, 10 }, "More looks smoother, and is more work for your computer."),
					With(kind, "With a bitrate, you know how big the file gets. With picture quality, every scene looks equally good, and the file gets as big as it needs to."),
					With({ "Bitrate (Mbit/s)", cvars.record_bitrate, 1, 200, 1 }, "More looks better and makes bigger files. With 20, one minute is about 150 MB.", constant ? Show::SEARCH : Show::ALL),
					With({ "Picture quality", cvars.record_quality, constant ? 1.0f : 0.0f, 100, 1 }, "70 to 80 is a good start. 100 hardly differs from the game, and makes very big files.", constant ? Show::ALL : Show::SEARCH),
					With(Choice("Video format", cvars.record_codec, { "H.264", "H.265" }, { "h264", "h265" }),
						"H.264 plays everywhere. H.265 looks better at the same size, but some programs can't play it.", Show::ALL),
					With(Choice("Made by", cvars.record_encoder, { "Automatic", "NVIDIA card (NVENC)", "Any graphics card", "Processor" }, { "auto", "nvenc", "gpu", "cpu" }),
						"Automatic tries an NVIDIA graphics card first, then another one, and then the processor.", Show::ALL),
					With(Switch("Use ffmpeg", cvars.record_ffmpeg, "No", "If it's there"),
						"It needs ffmpeg.exe in the plugin's folder. Without it, the encoder of Windows makes the videos, which can fail for big ones.", Show::ALL),
				};
				if (!HasFfmpeg())
					rows.push_back(With({ "ffmpeg.exe", nullptr, 0, 0, 1, { "Not there, click to get it" }, 0, [](int) { return OpenPage(FFMPEG_PAGE); } },
						"Opens the page for downloading it. Copy only ffmpeg.exe from the folder bin of that download to bxt_plugins\\camera."));
				return rows;
			}

			std::vector<Row> Defaults() override
			{
				using auto_switch::When;
				std::vector<Row> rows;
				const auto row = [](Following setting, const Row& row, Show show = Show::ALL) { return With(row, FollowingHelp(setting), show); };
				AddPart(rows, "Following", {
					row(DISTANCE, { "Distance", cvars.default_distance, 0, 1000, 5 }, Show::SIMPLE),
					row(HEIGHT, { "Height", cvars.default_height, -200, 400, 5 }, Show::SIMPLE),
					row(KEEP_ANGLE, Switch("After you turn it", cvars.default_keep_angle, "Goes back", "Keeps the angle")),
					row(SMOOTH, { "Smoothness", cvars.default_smooth, 0, 2, 0.05f }, Show::SIMPLE),
					row(STEADY, { "Steady in jumps", cvars.default_steady, 0, 1, 0.1f }),
					row(LEVEL, Switch("Up and down", cvars.default_level, "Follows you", "Locked")),
				});
				AddPart(rows, "Starting and stopping", {
					row(STARTS, Switch("Start following", cvars.default_wait, "Immediately", "Once you're in view")),
					row(OUT_OF_VIEW, StopRow("When out of view", cvars.default_stop)),
					row(OUT_SECONDS, { "Wait before that (seconds)", cvars.default_stop_time, 0, 10, 0.25f },
						Number(cvars.default_stop, FollowSettings::KEEP, FollowSettings::RETURN) != FollowSettings::KEEP ? Show::ALL : Show::SEARCH),
				});
				const auto when = static_cast<When>(static_cast<int>(Number(cvars.default_auto_when, 0, static_cast<float>(NEXT_COMES.size() - 1))));
				std::vector<Row> switching = {
					With({ "Next camera comes", cvars.default_auto_when, 0, 0, 1, NEXT_COMES, static_cast<int>(when), [](int value) {
						SetNumber(cvars.default_auto_when, static_cast<float>(value));
						return std::string();
					} }, "When the view changes to another camera by itself."),
				};
				if (when == When::TIME || when == When::SEEN)
					switching.push_back(With({ "Seconds", cvars.default_auto_seconds, 0.5f, 60, 0.5f }, "How long a camera stays."));
				if (when == When::VIEW)
					switching.push_back(With({ "Seconds out of view", cvars.default_auto_lost, 0, 10, 0.25f }, "How long you have to be out of its view."));
				if (when != When::NEVER)
					switching.push_back(With(Switch("Switch order", cvars.default_auto_random, "List order", "Random"), "Which camera comes after another one.", Show::ALL));
				switching.push_back(With({ "Glide seconds", cvars.default_select_time, 0, 10, 0.25f }, "How long the view takes to move to a camera. With 0 it's a cut.", Show::ALL));
				AddPart(rows, SWITCHING_PART, switching);
				for (auto& one : rows)
					one.help += " Only new cameras start with this.";
				return rows;
			}

			std::vector<Row> Kinds() override
			{
				std::vector<Row> rows;
				for (const auto& kind : camera::Kinds()) {
					rows.push_back(With({ kind.name, nullptr, 0, 0, 1, { kind.text }, 0,
						[name = kind.name](int) { return RunCommand(AddKindCommand, { name.c_str() }); } }, "Enter or a click adds a camera like this where you are."));
					rows.back().own = kind.own;
				}
				return rows;
			}

			// When the next camera gets selected.
			std::vector<Row> Switching(const PlacedCamera& camera)
			{
				using namespace auto_switch;
				std::vector<Row> rows;
				const auto add = [&](const Row& row, const std::string& help, Show show = Show::SIMPLE) { rows.push_back(With(row, help, show)); };
				auto on = Switch("Auto switching", cvars.auto_on, "Off", "On");
				on.value = On();
				add(on, "Turns switching on or off for every camera, also the moments of demos.");
				const auto when = static_cast<When>(camera.settings.auto_when);
				add({ "Next camera comes", cvars.auto_when, 0, 0, 1, NEXT_COMES,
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
					add(Switch("Switch order", cvars.auto_random, "List order", "Random"),
						when == When::VIEW ? "\"List order\" is the nearest camera that sees you here, and \"Random\" is any camera that does."
							: "Which camera comes after this one.", Show::ALL);
				add(Switch("Include in auto switching", cvars.auto_use, "No", "Yes"),
					"Whether this camera can come after another one. You can always select it yourself.", Show::ALL);
				add({ "Glide seconds", cvars.select_time, 0, 10, 0.25f }, "How long the view takes to move to this camera. With 0 it's a cut.", Show::ALL);
				add({ "These settings", nullptr, 0, 0, 1, { "Use for all cameras" }, 0, [](int) { return RunCommand(CopyCommand); } },
					"Copies the settings for switching to all other cameras on this map, but not whether they are skipped.", Show::ALL);
				add({ "Default settings", nullptr, 0, 0, 1, { "Use for this camera" }, 0, [this](int) {
					const auto placed = Selected();
					return placed ? UseDefaults(*placed, true) : std::string();
				} }, "Gives this camera the default settings for switching. They are in the options.", Show::ALL);
				// It changes what all new cameras do, so it takes two clicks.
				const bool asked = asked_camera == camera.id && Now() - asked_at <= ASK_SECONDS;
				add({ "Default for new cameras", nullptr, 0, 0, 1, { asked ? "Click again" : "Use these settings" }, 0, [this](int) {
					const auto placed = Selected();
					if (!placed)
						return std::string();
					if (asked_camera != placed->id || Now() - asked_at > ASK_SECONDS) {
						asked_camera = placed->id;
						asked_at = Now();
						return std::string("Click again to use these settings for switching on all new cameras.");
					}
					asked_camera = -1;
					return MakeDefaults(*placed, true);
				} }, "The settings for switching of this camera become the default settings.", Show::ALL);
				if (game->PlayingDemo())
					add({ "At this moment", nullptr, 0, 0, 1, { "Switch to this camera" }, 0, [](int) { return RunCommand(MomentCommand); } },
						"From now on, this camera always gets selected at this time of the demo.", Show::ALL);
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
					"The tab \"Campath\" is for making its campath. Without one, this camera stays.",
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
				case MenuAction::PICTURE:
				case MenuAction::HIDE_HUD:
				case MenuAction::SIMPLE:
					return true;
				case MenuAction::UNDO:
					return CanUndo();
				case MenuAction::RECORD:
					return Selected() || recording->Active();
				case MenuAction::GRID:
					return Selected() && (cameras[Map()].All().size() > 1 || camera::Enabled(cvars.grid));
				case MenuAction::NEXT:
				case MenuAction::PREVIOUS:
					return cameras[Map()].All().size() > 1;
				case MenuAction::TURN:
					return Selected() && Selected()->follow.mode == Follow::Mode::BEHIND;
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
				if (action == MenuAction::GRID && camera::Enabled(cvars.grid))
					return "Hide grid";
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
				case MenuAction::PLACE: return RunCommand(PlaceLastCommand);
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
				case MenuAction::GRID: return RunCommand(GridCommand);
				case MenuAction::NEXT: return RunCommand(NextCommand);
				case MenuAction::PREVIOUS: return RunCommand(PreviousCommand);
				case MenuAction::MOMENT: return RunCommand(auto_switch::MomentCommand);
				case MenuAction::LOCK: return RunCommand(LockCommand);
				case MenuAction::PICTURE:
					SetNumber(cvars.show, camera::Enabled(cvars.show) ? 0.0f : 1.0f);
					return "";
				case MenuAction::HIDE_HUD: return RunCommand(HudCommand);
				case MenuAction::SIMPLE:
					SetNumber(cvars.menu_simple, camera::Enabled(cvars.menu_simple) ? 0.0f : 1.0f);
					return "";
				case MenuAction::RECORD: return RunCommand(RecordCommand);
				case MenuAction::UNDO: return RunCommand(UndoCommand);
				case MenuAction::REMOVE: return RunCommand(RemoveCommand);
				case MenuAction::DEFAULTS: return placed ? UseDefaults(*placed, false) : "";
				case MenuAction::MAKE_DEFAULT: return placed ? MakeDefaults(*placed, false) : "";
				default: return "";
				}
			}
		};
	}

	std::string ModelText(const std::string& model)
	{
		const auto start = model.rfind('/') + 1, end = model.rfind(".mdl");
		return end == std::string::npos ? model : model.substr(start, end - start);
	}

	void KeepFollowMode(const PlacedCamera& camera, Follow::Mode mode)
	{
		follow_camera = camera.id;
		follow_mode = mode;
		waiting_camera = 0;
	}

	std::string WaitForAim(const PlacedCamera& camera, Follow::Mode mode)
	{
		KeepFollowMode(camera, mode);
		waiting_camera = camera.id;
		aimed_entity = 0;
		return "Aim at a monster or another moving thing now, and the camera follows it. You can close the menu for that.";
	}

	std::string UpdateAiming()
	{
		constexpr double SECONDS = 0.3; // So that it isn't something that the player only looks past.
		if (!waiting_camera)
			return "";
		const auto placed = Selected();
		if (!placed || placed->id != waiting_camera) {
			waiting_camera = 0;
			return "";
		}
		const int entity = FindAimed(Aim(*placed));
		if (std::exchange(aimed_entity, entity) != entity)
			aimed_at = Now();
		return entity && Now() - aimed_at >= SECONDS ? FollowAimed(0) : "";
	}

	MenuPart& CameraPart()
	{
		static Part part;
		return part;
	}
}
