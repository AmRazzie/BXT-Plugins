#include "game_menu.hpp"

#include <cmath>
#include <set>
#include <utility>

#include "HLSDK/public/keydefs.h"

#include "demo.hpp"
#include "demos.hpp"
#include "record.hpp"
#include "scene.hpp"

namespace camera
{
	namespace
	{
		// The key that opened the menu, and the one that was chosen in the menu for that.
		int opened_with = 0;
		std::string new_open_key;

		// What the menu shows and does. Most of it are the commands, whose answers it also shows.
		class GameMenuActions : public MenuActions
		{
		public:
			std::vector<std::string> Cameras() override
			{
				std::vector<std::string> names;
				for (const auto& camera : cameras[Map()].All())
					names.push_back(camera.name);
				return names;
			}

			int Selected() override
			{
				auto& list = cameras[Map()];
				return list.All().empty() ? 0 : static_cast<int>(list.Selected() - list.All().data());
			}

			void Select(int camera) override
			{
				const auto name = cameras[Map()].All()[camera].name;
				RunCommand(SelectCommand, { name.c_str() });
			}

			std::vector<Setting> Settings(MenuPage page) override
			{
				std::vector<Setting> settings;
				for (const auto& row : Rows(page)) {
					Setting setting;
					setting.name = row.name;
					setting.slider = row.values.empty();
					if (setting.slider) {
						setting.value = api->cvar_float(plugin, row.cvar);
						setting.text = NumberText(setting.value);
						setting.min = row.min;
						setting.max = row.max;
						setting.step = row.step;
					} else {
						setting.value = static_cast<float>(row.value);
						setting.text = row.values[row.value];
						setting.max = static_cast<float>(row.values.size() - 1);
					}
					settings.push_back(setting);
				}
				return settings;
			}

			std::string Set(MenuPage page, int setting, float value) override
			{
				const auto rows = Rows(page);
				if (setting >= static_cast<int>(rows.size()))
					return "";
				const auto& row = rows[setting];
				if (!row.values.empty())
					return row.choose(static_cast<int>(value));
				SetNumber(row.cvar, value);
				UpdateSettings();
				return "";
			}

			bool Recording() override
			{
				return recording->Active();
			}

			MenuDemo Demo() override
			{
				return !game->PlayingDemo() ? MenuDemo::NONE : demo::Paused() ? MenuDemo::PAUSED : MenuDemo::PLAYING;
			}

			bool RecordingDemo() override
			{
				return demo::Recording();
			}

			bool Locked() override
			{
				const auto placed = camera::Selected();
				return placed && placed->locked;
			}

			bool ShowsPicture() override
			{
				return Enabled(cvars.show);
			}

			std::string Run(MenuAction action) override
			{
				const auto placed = camera::Selected();
				switch (action) {
				case MenuAction::ADD: return RunCommand(AddCommand);
				case MenuAction::PLACE: return RunCommand(PlaceCommand);
				case MenuAction::CONTROL: {
					// It can already be on from before the menu was opened.
					const auto text = control::enabled ? "" : RunCommand(ControlCommand);
					if (control::enabled)
						CloseMenu();
					return text;
				}
				case MenuAction::SWITCH: return RunCommand(SwitchCommand);
				case MenuAction::LOCK: return RunCommand(LockCommand);
				case MenuAction::PICTURE:
					SetNumber(cvars.show, Enabled(cvars.show) ? 0.0f : 1.0f);
					return "";
				case MenuAction::RECORD_DEMO: return RunCommand(demo::RecordCommand);
				case MenuAction::DEMO_BACK: return RunCommand(demo::BackCommand);
				case MenuAction::DEMO_PAUSE: return RunCommand(demo::PauseCommand);
				case MenuAction::DEMO_FORWARD: return RunCommand(demo::ForwardCommand);
				case MenuAction::SAVE_ALL: return RunCommand(SaveAllCommand);
				case MenuAction::LOAD_ALL: return RunCommand(LoadAllCommand);
				case MenuAction::RECORD: return RunCommand(RecordCommand);
				case MenuAction::REMOVE: return RunCommand(RemoveCommand);
				case MenuAction::DEFAULTS:
					if (!placed)
						return "";
					placed->settings = DefaultSettings();
					ShowSettings();
					return "The camera has the default settings for following now.";
				case MenuAction::MAKE_DEFAULT:
					if (!placed)
						return "";
					for (const auto& setting : follow_settings)
						SetNumber(setting.standard, placed->settings.*setting.value);
					return "New cameras get these settings for following now.";
				default: return "";
				}
			}

			std::string Rename(const std::string& name) override
			{
				const auto text = RunCommand(RenameCommand, { name.c_str() });
				const auto placed = camera::Selected();
				return placed && placed->name == name ? "" : text;
			}

			std::string Keys() override
			{
				return Text(cvars.menu_keys);
			}

			std::string Position() override
			{
				return Text(cvars.menu_position);
			}

			void SetPosition(const std::string& position) override
			{
				api->cvar_set(plugin, cvars.menu_position, position.c_str());
			}

			void SetKeys(const std::string& keys) override
			{
				api->cvar_set(plugin, cvars.menu_keys, keys.c_str());
			}

			std::string OpenKey() override
			{
				const auto client = game->Client();
				const auto key = client ? client->Key_LookupBinding("bxt_camera_menu") : nullptr;
				return key ? key : "";
			}

			void SetOpenKey(const std::string& key) override
			{
				const auto old = OpenKey();
				if (!old.empty() && !SameName(old, key))
					api->run(plugin, ("unbind \"" + old + "\"").c_str());
				opened_with = 0;
				new_open_key = key;
				api->run(plugin, ("bind \"" + key + "\" \"bxt_camera_menu\"").c_str());
			}

			size_t LongestName() override
			{
				return 32;
			}

		private:
			struct Row
			{
				std::string name;
				bxt_cvar* cvar;
				float min, max, step;
				// Otherwise there are these to choose from.
				std::vector<std::string> values;
				int value = 0;
				std::function<std::string(int)> choose;
			};

			static std::string RunCommand(bxt_command_fn command, std::vector<const char*> args = {})
			{
				std::string text;
				printed = &text;
				command(plugin, static_cast<int>(args.size()), args.data(), nullptr);
				printed = nullptr;
				// This is for copying it from the console.
				const auto start = text.find(" To put it here again:");
				if (start != std::string::npos)
					text.erase(start, text.find('\n', start) - start);
				std::replace(text.begin(), text.end(), '\n', ' ');
				return text;
			}

			static Row Switch(const char* name, bxt_cvar* cvar, const char* off = "Off", const char* on = "On")
			{
				return { name, cvar, 0, 1, 1, { off, on }, Enabled(cvar), [cvar](int value) {
					SetNumber(cvar, static_cast<float>(value));
					UpdateSettings();
					return std::string();
				} };
			}

			// The files are only read when the page is opened, and after recording one.
			static std::vector<Row> DemoRows()
			{
				constexpr double CLOSED_SECONDS = 0.5;
				static std::vector<DemoFile> demos;
				static std::set<std::string> open = { demo::FOLDER };
				static double last = -100;
				static bool recorded = false;
				const double now = Now();
				if (now - last > CLOSED_SECONDS || recorded != demo::Recording())
					demos = FindDemos(demo::GameFolder());
				last = now;
				recorded = demo::Recording();

				std::vector<Row> rows;
				for (const auto& item : DemoTree(demos, open)) {
					const std::string indent(item.depth * 4, ' ');
					const auto path = item.path;
					if (!item.file) {
						const bool is_open = open.count(path) != 0;
						rows.push_back({ indent + (is_open ? "- " : "+ ") + item.name + "/", nullptr, 0, 0, 1,
							{ std::to_string(item.count) + (item.count == 1 ? " demo" : " demos") }, 0, [path](int) {
								if (!open.erase(path))
									open.insert(path);
								return std::string();
							} });
						continue;
					}
					const auto& file = *item.file;
					auto text = file.map + (file.seconds > 0 ? (file.map.empty() ? "" : ", ") + TimeText(file.seconds) : "");
					if (game->PlayingDemo() && SameName(demo::name, path))
						text = "Playing" + (text.empty() ? "" : ": " + text);
					rows.push_back({ indent + item.name, nullptr, 0, 0, 1, { text.empty() ? "Play" : text }, 0,
						[path](int) { return PlayDemo(path); } });
				}
				return rows;
			}

			static std::string PlayDemo(const std::string& name)
			{
				static std::string asked;
				static double asked_at = -100;
				constexpr double ASK_SECONDS = 5;
				if (!game->PlayingDemo() && (asked != name || Now() - asked_at > ASK_SECONDS)) {
					asked = name;
					asked_at = Now();
					return "This ends the game that you play now. Click again to play the demo \"" + name + "\".";
				}
				asked.clear();
				api->run(plugin, ("playdemo \"" + name + "\"").c_str());
				return "Starting the demo \"" + name + "\".";
			}

			static std::string SetFollow(int target)
			{
				const auto how = follow_mode == Follow::Mode::BEHIND ? "behind" : "look";
				if (target == 0)
					return RunCommand(FollowCommand, { "off" });
				if (target == 1)
					return RunCommand(FollowCommand, { "player", how });
				return RunCommand(FollowCommand, { "aim", how });
			}

			static std::string SetFollowMode(int value)
			{
				const auto placed = camera::Selected();
				if (value && placed && placed->locked)
					return "This camera is locked, so it can only look at something.";
				follow_mode = value ? Follow::Mode::BEHIND : Follow::Mode::LOOK;
				if (placed && placed->follow.mode != Follow::Mode::OFF) {
					placed->Restart();
					placed->follow.mode = follow_mode;
					follower.Reset();
				}
				return "";
			}

			// "models/zombie.mdl" is "zombie".
			static std::string ModelText(const std::string& model)
			{
				const auto start = model.rfind('/') + 1, end = model.rfind(".mdl");
				return end == std::string::npos ? model : model.substr(start, end - start);
			}

			static Row StopRow(const char* name, bxt_cvar* cvar)
			{
				const int value = static_cast<int>(Number(cvar, FollowSettings::KEEP, FollowSettings::RETURN));
				return { name, cvar, 0, 0, 1, { "Keeps following", "Stays there", "Goes back" }, value, [cvar](int value) {
					SetNumber(cvar, static_cast<float>(value));
					UpdateSettings();
					return std::string();
				} };
			}

			static std::vector<Row> Rows(MenuPage page)
			{
				if (page == MenuPage::DEMOS)
					return DemoRows();
				if (page == MenuPage::OPTIONS) {
					const bool moved = !Text(cvars.menu_position).empty();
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
						{ "Flying speed", cvars.speed, MIN_SPEED, 10, 0.1f },
						{ "Glide seconds", cvars.select_time, 0, 10, 0.25f },
						{ "Default distance", cvars.default_distance, 0, 1000, 5 },
						{ "Default height", cvars.default_height, -200, 400, 5 },
						{ "Default smoothness", cvars.default_smooth, 0, 2, 0.05f },
						{ "Default steadiness", cvars.default_steady, 0, 1, 0.1f },
						Switch("Default up, down", cvars.default_level, "Moves and turns", "Stays level"),
						Switch("Default start", cvars.default_wait, "Right away", "When it sees it"),
						StopRow("Default out of view", cvars.default_stop),
						{ "Default seconds", cvars.default_stop_time, 0, 10, 0.25f },
						{ "Menu position", nullptr, 0, 0, 1, { "Automatic", "Yours" }, moved, [](int value) {
							api->cvar_set(plugin, cvars.menu_position, "");
							return std::string(value ? "Drag the title of the menu to move it." : "");
						} },
					};
				}

				const auto placed = camera::Selected();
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
					{ "Follows", nullptr, 0, 0, 1, targets, !follows ? 0 : follow.entity ? 2 : 1, SetFollow },
					{ "How", nullptr, 0, 0, 1, { "Looks at it", "Moves behind it" }, follow_mode == Follow::Mode::BEHIND, SetFollowMode },
					{ "Distance", cvars.follow_distance, 0, 1000, 5 },
					{ "Height", cvars.follow_height, -200, 400, 5 },
					{ "Smoothness", cvars.follow_smooth, 0, 2, 0.05f },
					{ "Steady in jumps", cvars.follow_steady, 0, 1, 0.1f },
					Switch("Up and down", cvars.follow_level, "Moves and turns", "Stays level"),
					Switch("Starts", cvars.follow_wait, "Right away", "When it sees it"),
					StopRow("Out of view", cvars.follow_stop),
					{ "Seconds until then", cvars.follow_stop_time, 0, 10, 0.25f },
				};
			}

			// Also chosen while the camera doesn't follow anything.
			static Follow::Mode follow_mode;
			static int follow_camera;
		};
		Follow::Mode GameMenuActions::follow_mode = Follow::Mode::LOOK;
		int GameMenuActions::follow_camera = 0;

		GameMenuActions menu_actions;
		Menu menu(menu_actions);
		int menu_frames = 0; // Since the menu was drawn.

		struct GameCanvas : Canvas
		{
			explicit GameCanvas(const bxt_screen& screen)
			{
				width = screen.width;
				height = screen.height;
				line = std::max(screen.line_height, 8);
			}

			void Fill(const Area& area, const Color& color) override
			{
				FillRectangle(area, color);
			}

			void Text(int x, int y, const std::string& text, const Color& color) override
			{
				if (!text.empty())
					api->draw_text(plugin, x, y, text.c_str(), &color.r);
			}

			int TextWidth(const std::string& text) override
			{
				int length = 0, height = 0;
				if (const auto client = game->Client())
					client->pfnDrawConsoleStringLen(text.c_str(), &length, &height);
				return length;
			}
		};
	}

	bool MenuOpen()
	{
		return menu.IsOpen();
	}

	void CloseMenu()
	{
		menu.Close();
	}

	void MoveMenuPointer(cl_enginefunc_t& client, const Vec3& turned)
	{
		const auto setting = [&](const char* name) { return client.pfnGetCvarFloat(const_cast<char*>(name)); };
		const float x = setting("m_yaw") * setting("sensitivity"), y = setting("m_pitch") * setting("sensitivity");
		const float speed = Number(cvars.menu_speed, 0.05f, 20);
		if (x != 0 && y != 0)
			menu.MoveMouse(-std::remainder(turned.y, 360.0f) / x * speed, turned.x / y * speed);
	}

	namespace menu_keys
	{
		namespace
		{
			constexpr double SAME_MOMENT = 0.5;
			int last = 0; // The last key before the menu was open, which may have opened it.
			double last_time = 0;
			// The game shouldn't see that these are released.
			std::set<int> taken;
			bool shift = false;

			bool ConsoleOpen()
			{
				const auto client = game->Client();
				return client && client->Con_IsVisible();
			}
		}

		void Give(int key, bool closes)
		{
			if (closes && !menu.Typing())
				menu.Close();
			else
				menu.KeyDown(key, shift);
		}

		bool Take(int key, int down)
		{
			if (key == K_SHIFT)
				shift = down != 0;
			if (!down) {
				menu.KeyUp(key);
				return taken.erase(key) != 0;
			}
			if (!MenuOpen() || ConsoleOpen()) {
				last = key;
				last_time = Now();
				return false;
			}
			if (key == '`' || key == '~') {
				CloseMenu();
				return false;
			}
			taken.insert(key);
			// There's no console now, so the mouse is for the menu.
			control::in_game = true;
			Give(key, key == opened_with || (!new_open_key.empty() && KeyName(key) == new_open_key));
			return true;
		}
	}

	void BXT_CALL MenuCommand(bxt_plugin*, int, const char* const*, void*)
	{
		if (menu.IsOpen()) {
			menu.Close();
			return;
		}
		if (LoadedMap().empty())
			return;
		const bool console = menu_keys::ConsoleOpen();
		if (console)
			Print("Close the console to use the menu. To open it with a key: bind F8 bxt_camera_menu");
		// The same key also closes it.
		opened_with = !console && Now() - menu_keys::last_time < menu_keys::SAME_MOMENT ? menu_keys::last : 0;
		control::mouse_started = false;
		menu_frames = 0;
		UpdateSettings();
		menu.Open();
	}

	void DrawMenu(const bxt_screen& screen, const Area& picture)
	{
		menu_frames = 0;
		if (!menu.IsOpen())
			return;
		GameCanvas canvas(screen);
		menu.Draw(canvas, picture.width > 0 ? &picture : nullptr);
	}

	void UpdateMenu()
	{
		// Without a HUD, for example in the main menu, it can't have the keys.
		// Demos also have none while they load the next level, but then it stays.
		if (menu.IsOpen() && !game->PlayingDemo() && !demo::Moving() && ++menu_frames > 30)
			menu.Close();
	}
}
