#include "game_menu.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <iterator>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <utility>

#include "HLSDK/public/keydefs.h"

#include "demo.hpp"
#include "files.hpp"
#include "layout.hpp"
#include "pages.hpp"
#include "presets.hpp"
#include "record.hpp"
#include "scene.hpp"
#include "style.hpp"
#include "symbols.hpp"
#include "typing.hpp"
#include "usage.hpp"

namespace camera
{
	namespace
	{
		std::string FontText(const std::string& text)
		{
			std::string out;
			for (size_t i = 0; i < text.size();) {
				const auto first = static_cast<unsigned char>(text[i]);
				size_t end = i + 1;
				if (first >= 0xC0)
					while (end < text.size() && (static_cast<unsigned char>(text[end]) & 0xC0) == 0x80)
						++end;
				if (end == i + 1)
					out += text[i];
				else if (first < 0xC4)
					out += static_cast<char>((first << 6) | (static_cast<unsigned char>(text[i + 1]) & 0x3F));
				else
					out += '?';
				i = end;
			}
			return out;
		}

		// For each tab, and LAST_TAB.
		const char* const OPEN_COMMANDS[TAB_COUNT + 1] = { "bxt_camera_menu", "bxt_camera_path_menu", "bxt_camera_demo_menu", "bxt_camera_saves_menu", "bxt_camera_options_menu", "bxt_camera_last_menu" };
		int opened_with = 0; // The key that opened the menu.
		// The keys for them that were chosen in the menu. The plugin has these itself, so that they are the same in every
		// game folder. Binds of the game for the commands work too.
		const char* const OPEN_NAMES[TAB_COUNT + 1] = { "cameras", "campath", "demos", "saves", "options", "last" };
		const char NO_KEY[] = "NONE";

		std::map<std::string, std::string> OwnOpenKeys()
		{
			std::map<std::string, std::string> keys;
			std::istringstream stream(camera::Text(cvars.open_keys));
			for (std::string word; stream >> word;) {
				const auto equals = word.find('=');
				if (equals != std::string::npos && equals + 1 < word.size())
					keys[word.substr(0, equals)] = word.substr(equals + 1);
			}
			return keys;
		}

		void SetOwnOpenKey(MenuTab tab, const std::string& key)
		{
			auto keys = OwnOpenKeys();
			keys[OPEN_NAMES[static_cast<int>(tab)]] = key.empty() ? NO_KEY : key;
			std::string text;
			for (const auto& one : keys)
				text += (text.empty() ? "" : " ") + one.first + "=" + one.second;
			api->cvar_set(plugin, cvars.open_keys, text.c_str());
		}

		std::string OwnOpenKey(MenuTab tab)
		{
			const auto keys = OwnOpenKeys();
			const auto found = keys.find(OPEN_NAMES[static_cast<int>(tab)]);
			return found == keys.end() || found->second == NO_KEY ? "" : found->second;
		}

		std::string BoundOpenKey(MenuTab tab)
		{
			const auto client = game->Client();
			const auto key = client ? client->Key_LookupBinding(OPEN_COMMANDS[static_cast<int>(tab)]) : nullptr;
			return key ? key : "";
		}

		// Binds from before the plugin had its own keys.
		void TakeOpenKeys()
		{
			constexpr double SECONDS = 1;
			static double last = -SECONDS;
			if (Now() - last < SECONDS)
				return;
			last = Now();
			const auto keys = OwnOpenKeys();
			for (int i = 0; i <= TAB_COUNT; ++i) {
				const auto bound = BoundOpenKey(static_cast<MenuTab>(i));
				if (!keys.count(OPEN_NAMES[i]) && !bound.empty() && bound.find(' ') == std::string::npos)
					SetOwnOpenKey(static_cast<MenuTab>(i), bound);
			}
		}

		void RunInGame(MenuAction action);
		std::string ChooseLayout(ButtonLayout layout);
		std::string ResetPositions();
		std::string EditOrder();
		std::string ResetSize(bool reset);
		void Tell(const std::string& text);
		void OpenTab(MenuTab tab);

		const char* const DEMO_UNUSED[] = { "+forward", "+back", "+moveleft", "+moveright", "+left", "+right", "+jump", "+duck", "+speed",
			"+attack", "+attack2", "+use", "+reload" };

		// The player moves or shoots with this. While a demo plays, these commands do nothing, except for flying a camera.
		bool IsForPlayer(const std::string& binding)
		{
			if (binding.empty() || binding[0] != '+')
				return false;
			if (!game->PlayingDemo() || control::enabled)
				return true;
			return std::find(std::begin(DEMO_UNUSED), std::end(DEMO_UNUSED), binding) == std::end(DEMO_UNUSED);
		}

		// The same, but the buttons are more important than shooting, because the player holds the key for them.
		bool IsForWalking(const std::string& binding)
		{
			const char* const walking[] = { "+forward", "+back", "+moveleft", "+moveright", "+moveup", "+movedown", "+left", "+right", "+jump", "+duck",
				"+speed", "+strafe" };
			return IsForPlayer(binding) && std::find(std::begin(walking), std::end(walking), binding) != std::end(walking);
		}

		std::unique_ptr<PinPresets> presets;

		// What a preset has.
		std::vector<bxt_cvar*> PresetVariables()
		{
			return { cvars.buttons_position, cvars.buttons_layout, cvars.buttons_columns, cvars.buttons_order, cvars.controls_position,
				cvars.controls_columns, cvars.demos_position, cvars.menu_sizes, cvars.own_menus };
		}

		std::string PresetName(size_t variable)
		{
			const char* const names[] = { "buttons", "layout", "buttons_columns", "order", "controls", "controls_columns", "demos", "sizes", "own_menus" };
			return names[variable];
		}

		std::string PresetsNotWritten()
		{
			return "This file couldn't be written: " + presets->Path().u8string();
		}

		// What the menu shows and does. Most of it are the commands, whose answers it also shows.
		float menu_scale = 1; // Pixels of the screen for each unit of the menus.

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
				SelectCamera(camera);
			}

			void ClickScreen(float x, float y) override
			{
				x *= menu_scale;
				y *= menu_scale;
				const auto camera = GridCameraAt(x, y);
				if (!camera) {
					click::Press(x, y);
					return;
				}
				usage::Other("Selecting a camera in the grid");
				SelectCamera(static_cast<int>(camera - &cameras[Map()].At(0)));
			}

			std::vector<Setting> Settings(MenuTab tab, MenuPage page) override
			{
				std::vector<Setting> settings;
				for (const auto& row : Rows(tab, page)) {
					Setting setting;
					setting.name = row.name;
					setting.slider = row.values.empty();
					setting.choices = row.values;
					setting.columns = row.columns;
					setting.folder = row.folder;
					setting.help = row.help;
					setting.plays = row.plays;
					setting.path = row.path;
					setting.part = row.part;
					setting.group = row.group;
					setting.show = row.show;
					setting.info = row.info;
					setting.own = row.own;
					if (setting.slider) {
						setting.value = row.cvar ? api->cvar_float(plugin, row.cvar) : row.number;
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

			bool Simple() override
			{
				return camera::Enabled(cvars.menu_simple);
			}

			std::string Set(MenuTab tab, MenuPage page, int setting, float value) override
			{
				const auto rows = Rows(tab, page);
				if (setting >= static_cast<int>(rows.size()))
					return "";
				const auto& row = rows[setting];
				if (!row.values.empty())
					return row.choose(static_cast<int>(value));
				if (!row.cvar)
					return row.set_number(value);
				SetNumber(row.cvar, value);
				UpdateSettings();
				return "";
			}

			std::string PlayFolder(int setting) override
			{
				const auto rows = Rows(MenuTab::DEMOS, MenuPage::MAIN);
				return setting < static_cast<int>(rows.size()) ? rows[setting].play_folder() : "";
			}

			std::vector<DemoFile> AllDemos() override
			{
				return camera::AllDemos();
			}

			int ShowDemo(const std::string& name) override
			{
				return camera::ShowDemo(name);
			}

			void ReadDemos() override
			{
				camera::ReadDemos();
			}

			bool IsOn(MenuAction action) override
			{
				return Part(action).IsOn(action);
			}

			bool Enabled(MenuAction action) override
			{
				return Part(action).Enabled(action);
			}

			std::string Text(MenuAction action) override
			{
				return Part(action).Text(action);
			}

			std::string Run(MenuAction action) override
			{
				return Part(action).Run(action);
			}

			DemoOrder Order() override
			{
				return ReadOrder(camera::Text(cvars.demo_sort));
			}

			void SetOrder(const DemoOrder& order) override
			{
				api->cvar_set(plugin, cvars.demo_sort, OrderText(order).c_str());
			}

			Timeline DemoTimeline() override
			{
				return demo::GetTimeline();
			}

			std::string MoveDemo(double position) override
			{
				usage::Other("Moving in a demo with the timeline");
				return RunCommand(demo::GotoCommand, { std::to_string(position).c_str() });
			}

			std::vector<float> DemoSpeeds() override { return demo::Speeds(); }
			float DemoSpeed() override { return demo::Speed(); }
			void SetDemoSpeed(float speed) override { SetNumber(cvars.demo_speed, speed); }

			std::string Rename(const std::string& name) override
			{
				const auto text = RunCommand(RenameCommand, { name.c_str() });
				const auto placed = camera::Selected();
				return placed && placed->name == name ? "" : text;
			}

			std::string Keys() override
			{
				return camera::Text(cvars.menu_keys);
			}

			std::string Position() override
			{
				return camera::Text(cvars.menu_position);
			}

			void SetPosition(const std::string& position) override
			{
				api->cvar_set(plugin, cvars.menu_position, position.c_str());
			}

			std::string ButtonsPosition() override
			{
				return camera::Text(cvars.buttons_position);
			}

			void SetButtonsPosition(const std::string& position) override
			{
				api->cvar_set(plugin, cvars.buttons_position, position.c_str());
			}

			std::string ControlsPosition() override
			{
				return camera::Text(cvars.controls_position);
			}

			void SetControlsPosition(const std::string& position) override
			{
				api->cvar_set(plugin, cvars.controls_position, position.c_str());
			}

			ButtonLayout Layout() override
			{
				return static_cast<ButtonLayout>(static_cast<int>(Number(cvars.buttons_layout, 0, LAYOUT_COUNT - 1)));
			}

			void SetLayout(ButtonLayout layout) override
			{
				SetNumber(cvars.buttons_layout, static_cast<float>(layout));
			}

			int Columns(bool controls) override
			{
				return static_cast<int>(Number(controls ? cvars.controls_columns : cvars.buttons_columns, 1, 12));
			}

			void SetColumns(bool controls, int columns) override
			{
				SetNumber(controls ? cvars.controls_columns : cvars.buttons_columns, static_cast<float>(columns));
			}

			std::string ButtonOrder() override
			{
				return camera::Text(cvars.buttons_order);
			}

			void SetButtonOrder(const std::string& order) override
			{
				api->cvar_set(plugin, cvars.buttons_order, order.c_str());
			}

			std::string DemosPosition() override
			{
				return camera::Text(cvars.demos_position);
			}

			void SetDemosPosition(const std::string& position) override
			{
				api->cvar_set(plugin, cvars.demos_position, position.c_str());
			}

			std::string Sizes() override
			{
				return camera::Text(cvars.menu_sizes);
			}

			void SetSizes(const std::string& sizes) override
			{
				api->cvar_set(plugin, cvars.menu_sizes, sizes.c_str());
			}

			std::string OwnMenus() override
			{
				return camera::Text(cvars.own_menus);
			}

			void SetOwnMenus(const std::string& menus) override
			{
				api->cvar_set(plugin, cvars.own_menus, menus.c_str());
			}

			Lock LockOf(int camera) override
			{
				const auto& all = cameras[Map()].All();
				if (camera < 0 || camera >= static_cast<int>(all.size()) || (all[camera].follow.mode == Follow::Mode::BEHIND && !all[camera].locked))
					return Lock::IMPOSSIBLE;
				return all[camera].locked ? Lock::LOCKED : Lock::OPEN;
			}

			std::string ToggleLock(int camera) override
			{
				return RunCommand(LockCommand, { std::to_string(camera + 1).c_str() });
			}

			std::vector<std::string> SaveNames() override { return camera::SaveNames(); }
			int SelectedSaveName() override { return camera::SelectedSaveName(); }
			void ClickSave(int name) override { camera::ClickSave(name); }
			void MoveSave(int direction) override { camera::MoveSave(direction); }
			std::string NameOfSave() override { return camera::NameOfSave(); }
			std::vector<std::string> SaveChoices() override { return camera::SaveChoices(); }
			std::string SaveNew(int choice, const std::string& name) override { return camera::SaveNew(choice, name); }
			std::string DefaultSaveName(int choice) override { return camera::DefaultSaveName(choice); }
			std::string RenameSave(const std::string& name) override { return RenameSelectedSave(name); }

			std::vector<std::string> Presets() override
			{
				// The menu asks in every frame.
				constexpr double SECONDS = 1;
				if (std::abs(Now() - presets_read) >= SECONDS) {
					presets_read = Now();
					preset_names.clear();
					for (const auto& preset : presets->All())
						preset_names.push_back(preset.first);
				}
				return preset_names;
			}

			std::string SavePreset(const std::string& name) override
			{
				if (!SavedCameras::ValidName(name) || name.find_first_of("[]") != std::string::npos)
					return "This name can't be used.";
				PinPresets::Values values;
				const auto variables = PresetVariables();
				for (size_t i = 0; i < variables.size(); ++i)
					values[PresetName(i)] = camera::Text(variables[i]);
				presets_read = -100;
				usage::Other("Saving a preset of pinned menus");
				return presets->Save(name, values) ? "" : PresetsNotWritten();
			}

			std::string LoadPreset(const std::string& name) override
			{
				for (const auto& preset : presets->All()) {
					if (preset.first != name)
						continue;
					usage::Other("Loading a preset of pinned menus");
					const auto variables = PresetVariables();
					for (size_t i = 0; i < variables.size(); ++i) {
						const auto value = preset.second.find(PresetName(i));
						if (value != preset.second.end())
							api->cvar_set(plugin, variables[i], value->second.c_str());
					}
					return "";
				}
				return "This preset isn't in the file anymore.";
			}

			std::string RemovePreset(const std::string& name) override
			{
				presets_read = -100;
				usage::Other("Removing a preset of pinned menus");
				return presets->Remove(name) ? "" : PresetsNotWritten();
			}

			bool Asked() override
			{
				return DemoAsked();
			}

			std::string RenameDemo(const std::string& path, const std::string& name) override
			{
				return camera::RenameDemo(path, name);
			}

			std::string DeleteDemo(const std::string& path) override
			{
				return camera::DeleteDemo(path);
			}

			void Tell(const std::string& text) override
			{
				camera::Tell(text);
			}

			float MenuTransparency() override
			{
				return HasSharedMenus() ? 0 : Number(cvars.menu_transparency, 0, 100) / 100;
			}

			float ButtonsTransparency() override
			{
				return Number(cvars.buttons_transparency, 0, 100) / 100;
			}

			std::vector<std::string> PlayerKeys() override
			{
				std::vector<std::string> commands(std::begin(DEMO_UNUSED), std::end(DEMO_UNUSED));
				const bool walking = MenuSharesKeys();
				for (const auto other : { "+moveup", "+movedown", "+strafe", "+klook", "+mlook", "+jlook", "+showscores", "+voicerecord", "+commandmenu", "+graph" })
					commands.push_back(other);
				std::vector<std::string> keys;
				const auto client = game->Client();
				for (const auto& command : commands) {
					const auto key = client && (walking ? IsForWalking(command) : IsForPlayer(command)) ? client->Key_LookupBinding(command.c_str()) : nullptr;
					if (!key || !*key)
						continue;
					keys.push_back(key);
					for (auto& letter : keys.back())
						letter = static_cast<char>(std::toupper(static_cast<unsigned char>(letter)));
				}
				return keys;
			}

			void RunInGame(MenuAction action) override
			{
				camera::RunInGame(action);
			}

			void SetKeys(const std::string& keys) override
			{
				api->cvar_set(plugin, cvars.menu_keys, keys.c_str());
			}

			bool KeysInGame() override
			{
				return camera::Enabled(cvars.game_keys);
			}

			bool KeysNeedPointer() override
			{
				return !game->PlayingDemo();
			}

			void SetKeysInGame(bool on) override
			{
				SetNumber(cvars.game_keys, on);
			}

			std::string SaveKind(const std::string& name) override
			{
				const auto text = RunCommand(SaveKindCommand, { name.c_str() });
				return text.rfind("Saved", 0) == 0 ? "" : text;
			}

			std::string RemoveKind(int kind) override
			{
				const auto rows = Rows(MenuTab::CAMERAS, MenuPage::KINDS);
				return kind < static_cast<int>(rows.size()) ? RunCommand(RemoveKindCommand, { rows[kind].name.c_str() }) : "";
			}

			std::string OpenKey(MenuTab tab) override
			{
				const auto own = OwnOpenKey(tab);
				return own.empty() ? BoundOpenKey(tab) : own;
			}

			std::string AnswerFfmpeg(Ffmpeg answer) override
			{
				if (answer == Ffmpeg::PAGE)
					return OpenPage(FFMPEG_PAGE);
				if (answer == Ffmpeg::FOLDER)
					return OpenFolder(plugin_folder);
				SetNumber(cvars.record_ffmpeg, 0);
				return "Windows makes your videos from now on. \"Use ffmpeg\" in the options for recording changes that.";
			}

			void SetOpenKey(MenuTab tab, const std::string& key) override
			{
				const auto old = BoundOpenKey(tab);
				if (!old.empty() && !SameName(old, key))
					api->run(plugin, ("unbind \"" + old + "\"").c_str());
				opened_with = 0;
				SetOwnOpenKey(tab, key);
			}

			double Time() override
			{
				return Now();
			}

			int GuideStep() override
			{
				return static_cast<int>(Number(cvars.guide_step, -1, 8));
			}

			void SetGuideStep(int step) override
			{
				SetNumber(cvars.guide_step, static_cast<float>(step));
			}

			GuideFacts ForGuide() override
			{
				const auto placed = camera::Selected();
				GuideFacts facts;
				facts.cameras = static_cast<int>(cameras[Map()].All().size());
				facts.follows = placed && placed->follow.mode != Follow::Mode::OFF && placed->follow.Player();
				facts.flies = freecam::Flies();
				facts.demo = game->PlayingDemo();
				return facts;
			}

			size_t LongestName() override
			{
				return 32;
			}

		private:
			std::vector<std::string> preset_names;
			double presets_read = -100;

			static MenuPart& Part(MenuTab tab)
			{
				return tab == MenuTab::SAVES ? SavesPart() : tab == MenuTab::DEMOS ? DemoPart() : tab == MenuTab::PATH ? PathPart() : CameraPart();
			}

			static MenuPart& Part(MenuAction action)
			{
				return Part(IsForSaves(action) ? MenuTab::SAVES : action >= MenuAction::PLAY ? MenuTab::DEMOS : action >= MenuAction::PATH_ADD ? MenuTab::PATH : MenuTab::CAMERAS);
			}

			static std::vector<Row> Rows(MenuTab tab, MenuPage page)
			{
				switch (page) {
				case MenuPage::MAIN: return Part(tab).Main();
				case MenuPage::KINDS: return CameraPart().Kinds();
				case MenuPage::CAMERA_OPTIONS: return CameraPart().Options();
				case MenuPage::NEW_CAMERA_OPTIONS: return CameraPart().Defaults();
				case MenuPage::PATH_OPTIONS: return PathPart().Options();
				case MenuPage::DEMO_OPTIONS: return DemoPart().Options();
				case MenuPage::MENU_OPTIONS: return MenuOptions();
				default: return {};
				}
			}

			static std::vector<Row> MenuOptions()
			{
				const bool moved = !camera::Text(cvars.menu_position).empty();
				auto simple = Switch("Settings in the menu", cvars.menu_simple, "All", "Simple");
				simple.help = "Simple only shows the settings that most people need for a camera. The options and the search always have all of them.";
				Row position{ "Position", nullptr, 0, 0, 1, { "Automatic", "Yours" }, moved, [](int value) {
					api->cvar_set(plugin, cvars.menu_position, "");
					return std::string(value ? "Drag the top of the menu to move it." : "");
				} };
				position.help = "Automatic is next to the camera's picture. Drag the top of the menu to move it.";
				position.show = Show::ALL;
				const bool sized = camera::Text(cvars.menu_sizes).find("menu=") != std::string::npos;
				Row size{ "Size", nullptr, 0, 0, 1, { "Automatic", "Yours" }, sized, [](int value) { return ResetSize(value == 0); } };
				size.help = "Drag the bottom right corner of the menu to change its size. That also works for pinned menus.";
				size.show = Show::ALL;
				Row speed{ "Pointer speed", cvars.menu_speed, 0.1f, 5, 0.1f };
				speed.help = "How fast the mouse moves the pointer in the menu.";
				Row menu{ "Transparency", cvars.menu_transparency, 0, 100, 5 };
				menu.help = "How much you see through the menu, in percent. The text stays as it is.";
				Row buttons{ "Transparency", cvars.buttons_transparency, 0, 100, 5 };
				buttons.help = "How much you see through the pinned buttons, in percent.";
				std::vector<Row> rows;

				const auto layout = static_cast<ButtonLayout>(static_cast<int>(Number(cvars.buttons_layout, 0, LAYOUT_COUNT - 1)));
				Row layouts{ "Layout", nullptr, 0, 0, 1, { "One block", "Groups that snap" }, static_cast<int>(layout), [](int value) {
					return ChooseLayout(static_cast<ButtonLayout>(value));
				} };
				layouts.help = layout == ButtonLayout::BLOCK ? "All buttons are together. Drag them where you want them."
					: "The buttons of the tab and the controls for every tab. Drag each group, and it snaps to edges and the other ones.";
				layouts.show = Show::ALL;
				rows.push_back(layouts);
				if (layout == ButtonLayout::GROUPS) {
					rows.push_back({ "Tab, in a row", cvars.buttons_columns, 1, 12, 1 });
					rows.back().help = "How many buttons of the tab are next to each other, if there's room.";
					rows.back().show = Show::ALL;
					rows.push_back({ "Controls, in a row", cvars.controls_columns, 1, 6, 1 });
					rows.back().help = "The same for the buttons that every tab has.";
					rows.back().show = Show::ALL;
				}
				Row order{ "Order of buttons", nullptr, 0, 0, 1, { "Edit order" }, 0, [](int) { return EditOrder(); } };
				order.help = "Lets you drag the buttons into another order, in the menu and on the screen.";
				rows.push_back(order);
				Row reset{ "Places of buttons", nullptr, 0, 0, 1, { "Reset" }, 0, [](int) { return ResetPositions(); } };
				reset.help = "The buttons get their first order again, and the pinned ones go back to where they were at first.";
				rows.push_back(reset);
				rows.push_back(buttons);
				std::vector<Row> page;
				// The shared look has one pointer speed and transparency for all menus, which the Plugins menu changes.
				if (HasSharedMenus())
					AddPart(page, "Look", { simple, position, size });
				else
					AddPart(page, "Look", { simple, position, size, speed, menu });
				AddPart(page, "Pinned buttons", rows);
				return page;
			}
		};

		GameMenuActions menu_actions;
		Menu menu(menu_actions);
		int menu_frames = 0; // Since the menu was drawn.
		int menu_uses = 0;

		std::string ChooseLayout(ButtonLayout layout)
		{
			return menu.ChooseLayout(layout);
		}

		std::string ResetPositions()
		{
			return menu.ResetPositions();
		}

		std::string EditOrder()
		{
			return menu.EditOrder();
		}

		// For the whole menu, and not for what is pinned.
		std::string ResetSize(bool reset)
		{
			if (!reset)
				return "Drag the bottom right corner of the menu to change its size.";
			auto sizes = ReadSizes(menu_actions.Sizes());
			sizes.erase("menu");
			menu_actions.SetSizes(SizesText(sizes));
			return "";
		}

		bool shared_pointer = false; // The plugin system shows it, and draws it.
		bool pointer_refused = false; // The menu of another plugin has it.
		bool bar_open = false; // The plugin system knows that the whole menu is open.
		int pointer_key = 0; // The player holds it to use the menu, or a right click kept the pointer after that.
		bool pointer_down = false, pointer_stays = false;
		bool shows_hud = false; // The HUD was hidden when the player pressed that key.

		void StopPointer()
		{
			pointer_key = 0;
			pointer_stays = shows_hud = false;
			control::StopTurning();
			// Picking has its own pointer, whatever the player holds.
			if (!pick::Active())
				menu.Point(false);
		}

		bool reopens = false; // The menu was open before the player picked something.

		// Returns false if the key isn't for that.
		bool PressPointer(int key)
		{
			if (!menu.IsPointerKey(key))
				return false;
			// The system repeats keys that are held down.
			if (std::exchange(pointer_down, true))
				return true;
			if (pointer_stays) {
				StopPointer();
				return true;
			}
			pointer_key = key;
			shows_hud = Enabled(cvars.hide_hud);
			usage::Button(MenuAction::POINTER, "key");
			control::mouse_started = false;
			menu.Point(true);
			return true;
		}
		// What a key did while the menu was closed.
		std::string notice;
		double notice_time = -100;

		void ShowNotice(const std::string& text)
		{
			notice = text;
			notice_time = Now();
		}

		void Tell(const std::string& text)
		{
			ShowNotice(text);
			Print(text);
		}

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
					api->draw_text(plugin, x, y, FontText(text).c_str(), &color.r);
			}

			int TextWidth(const std::string& text) override
			{
				int length = 0, height = 0;
				if (const auto client = game->Client())
					client->pfnDrawConsoleStringLen(FontText(text).c_str(), &length, &height);
				return length;
			}
		};
		// The menus with the drawing tools of the plugin system, where a unit is a pixel at a menu size of 100%.
		struct MenuCanvas : Canvas
		{
			explicit MenuCanvas(const bxt_menu_look& look)
			{
				styled = true;
				own_pointer = !shared_pointer && !pointer_refused;
				width = static_cast<int>(look.width);
				top = static_cast<int>(std::ceil(look.top));
				height = static_cast<int>(look.height);
				// The rows are line + 8 high.
				line = std::max(static_cast<int>(look.row_height) - 8, static_cast<int>(look.text_size) + 3);
			}

			void Fill(const Area& area, const Color& color) override { Box(area, color, 0); }

			void Box(const Area& area, const Color& color, int radius) override
			{
				if (color.a > 0 && area.width > 0 && area.height > 0)
					api->menu_fill(plugin, static_cast<float>(area.x), static_cast<float>(area.y), static_cast<float>(area.width),
						static_cast<float>(area.height), &color.r, static_cast<float>(radius));
			}

			void Border(const Area& area, const Color& color, int radius) override
			{
				api->menu_border(plugin, static_cast<float>(area.x), static_cast<float>(area.y), static_cast<float>(area.width),
					static_cast<float>(area.height), &color.r, static_cast<float>(radius));
			}

			void Text(int x, int y, const std::string& text, const Color& color) override { Write(x, y, text, color, BXT_FONT_NORMAL); }
			void Heading(int x, int y, const std::string& text, const Color& color) override { Write(x, y, text, color, BXT_FONT_BOLD); }

			void Write(int x, int y, const std::string& text, const Color& color, bxt_font font)
			{
				// A little wider than the text, so that it isn't cut off. It was already cut where it had to be.
				if (!text.empty())
					api->menu_text(plugin, static_cast<float>(x), static_cast<float>(y), api->menu_text_width(plugin, text.c_str(), font) + 2,
						static_cast<float>(line), text.c_str(), &color.r, font, BXT_ALIGN_LEFT);
			}

			int TextWidth(const std::string& text) override
			{
				return static_cast<int>(std::ceil(api->menu_text_width(plugin, text.c_str(), BXT_FONT_NORMAL)));
			}

			void Dot(int x, int y, int diameter, const Color& color) override
			{
				api->menu_circle(plugin, static_cast<float>(x), static_cast<float>(y), static_cast<float>(diameter), &color.r);
			}

			bool Icon(Symbol symbol, const Area& area, const Color& color) override
			{
				bxt_icon icon;
				switch (symbol) {
				case Symbol::PREVIOUS: icon = BXT_ICON_PREVIOUS; break;
				case Symbol::BACK: icon = BXT_ICON_BACK; break;
				case Symbol::PLAY: icon = BXT_ICON_PLAY; break;
				case Symbol::PAUSE: icon = BXT_ICON_PAUSE; break;
				case Symbol::FORWARD: icon = BXT_ICON_FORWARD; break;
				case Symbol::NEXT: icon = BXT_ICON_NEXT; break;
				case Symbol::RECORD: icon = BXT_ICON_RECORD; break;
				case Symbol::PIN: icon = BXT_ICON_PIN; break;
				case Symbol::MINUS: icon = BXT_ICON_MINUS; break;
				case Symbol::PLUS: icon = BXT_ICON_PLUS; break;
				case Symbol::FOLDER: icon = BXT_ICON_FOLDER; break;
				case Symbol::LOCKED: icon = BXT_ICON_LOCK; break;
				case Symbol::UNLOCKED: icon = BXT_ICON_UNLOCK; break;
				case Symbol::CLOSE: icon = BXT_ICON_CLOSE; break;
				default: return false;
				}
				api->menu_icon(plugin, static_cast<float>(area.x), static_cast<float>(area.y), static_cast<float>(area.width),
					static_cast<float>(area.height), icon, &color.r);
				return true;
			}
		};

		// The player's colors for all menus.
		void UseLook(const bxt_menu_look& look)
		{
			const auto color = [](const float* from, float alpha = 1) { return Color{ from[0], from[1], from[2], from[3] * alpha }; };
			const auto mix = [](const float* from, const float* to, float part) {
				return Color{ from[0] + (to[0] - from[0]) * part, from[1] + (to[1] - from[1]) * part, from[2] + (to[2] - from[2]) * part };
			};
			BACKGROUND = color(look.background);
			DARK = { 0, 0, 0, 0.25f };
			BUTTON = color(look.control);
			HOVER = mix(look.control, look.text, 0.12f);
			SELECTED = mix(look.background, look.accent, 0.235f);
			SELECTED_IN_BOX = color(look.accent, 0.18f);
			ACCENT = color(look.accent);
			WHITE = color(look.text);
			GRAY = color(look.gray_text);
			DISABLED = mix(look.background, look.gray_text, 0.5f);
			RED = color(look.error);
			TITLE = color(look.title);
			EDGE = color(look.border);
			DIVIDER = color(look.divider);
		}

		bool ReadLook(bxt_menu_look& look)
		{
			if (!HasSharedMenus())
				return false;
			look = {};
			api->menu_look(plugin, &look, sizeof(look));
			menu_scale = look.scale > 0 ? look.scale : 1;
			return true;
		}

		// Tells the plugin system while the whole menu is open, which shows the bar for switching menus and closes the
		// menus of other plugins. Pinned things don't count.
		void SyncBar()
		{
			if (api->version < 12)
				return;
			const bool wanted = menu.IsOpen() && !LoadedMap().empty();
			if (wanted && !bar_open) {
				bar_open = api->menu_open(plugin, 1) != 0;
			} else if (!wanted && bar_open) {
				api->menu_open(plugin, 0);
				bar_open = false;
			}
		}

		// Shows the pointer that all menus share while a menu has the mouse, and follows it. Showing it also closes the menu
		// of another plugin.
		void SyncPointer()
		{
			if (!HasSharedMenus())
				return;
			// This is first, as the pointer can only be shown then while another menu is open.
			SyncBar();
			// While the player turns a camera, the mouse is read for that instead.
			const bool wanted = MenuHasMouse() && !control::Turning();
			if (wanted && !shared_pointer) {
				shared_pointer = api->mouse_show(plugin, 0) != 0;
				// The menu of another plugin has it, and pinned things don't close that.
				pointer_refused = !shared_pointer && api->version >= 12;
			} else if (!wanted && shared_pointer) {
				api->mouse_hide(plugin);
				shared_pointer = false;
			}
			if (!wanted)
				pointer_refused = false;
			if (pointer_refused)
				menu.PointAt(-1, -1);
			float x = 0, y = 0;
			if (shared_pointer && api->menu_mouse(plugin, &x, &y))
				menu.PointAt(x, y);
		}
	}

	bool HasSharedMenus()
	{
		return api->version >= 11;
	}

	bool MenuPointerShared()
	{
		// Also while the menu of another plugin has it, as reading the mouse would move the system's pointer.
		return shared_pointer || pointer_refused;
	}

	void BXT_CALL MenuMouseLost(bxt_plugin*, const char*, void*)
	{
		shared_pointer = false;
		if (bar_open) {
			api->menu_open(plugin, 0);
			bar_open = false;
		}
		// Loading takes it away too, and then the menu stays.
		if (LoadedMap().empty())
			return;
		// Another menu has the pointer now.
		menu.Close();
		if (pointer_key)
			StopPointer();
	}

	void StartMenuTyping()
	{
		StartTyping([](const std::string& text) {
			// From now on, keys don't type by their place on a US keyboard.
			menu.system_typing = true;
			const auto client = game->Client();
			if (MenuOpen() && menu.Typing() && !menu.ChoosingKey() && !(client && client->Con_IsVisible()))
				menu.TypeText(text);
		});
	}

	std::string RunCommand(bxt_command_fn command, std::vector<const char*> args)
	{
		std::string text;
		printed = &text;
		usage::FromMenu(command);
		command(plugin, static_cast<int>(args.size()), args.data(), nullptr);
		printed = nullptr;
		// This is for copying it from the console.
		const auto start = text.find(" To put it here again:");
		if (start != std::string::npos)
			text.erase(start, text.find('\n', start) - start);
		std::replace(text.begin(), text.end(), '\n', ' ');
		return text;
	}

	void AddPart(std::vector<Row>& page, const std::string& name, std::vector<Row> rows)
	{
		for (auto& row : rows) {
			row.part = name;
			page.push_back(std::move(row));
		}
	}

	Row With(Row row, const std::string& help, Show show)
	{
		row.help = help;
		row.show = show;
		return row;
	}

	Row Switch(const char* name, bxt_cvar* cvar, const char* off, const char* on)
	{
		return { name, cvar, 0, 1, 1, { off, on }, Enabled(cvar), [cvar](int value) {
			SetNumber(cvar, static_cast<float>(value));
			UpdateSettings();
			return std::string();
		} };
	}

	bool MenuOpen()
	{
		return menu.IsOpen();
	}

	bool MenuShowsCameras()
	{
		return menu.IsOpen() && (menu.Tab() == MenuTab::CAMERAS || menu.Tab() == MenuTab::PATH);
	}

	bool MenuShowsDemos()
	{
		return menu.IsOpen() || (menu.DemosDetached() && !NoHud());
	}

	bool MenuBusy()
	{
		return menu.IsOpen() && menu.Busy();
	}

	bool MenuHasMouse()
	{
		if (pick::Active())
			return true;
		if (menu.IsOpen())
			return pointer_key || !menu.OpenNeedsPointerKey();
		return pointer_key && (menu.Detached() || view->HasGrid()) && !NoHud();
	}

	bool PointsBesideMenus(float& x, float& y)
	{
		const bool beside = MenuHasMouse() && menu.PointsBeside(x, y);
		if (beside) {
			x *= menu_scale;
			y *= menu_scale;
		}
		return beside;
	}

	void PointerPlace(float& x, float& y)
	{
		menu.PointsBeside(x, y);
		x *= menu_scale;
		y *= menu_scale;
	}

	bool MenuShowsHud()
	{
		return shows_hud && pointer_key;
	}

	void StopShowingHud()
	{
		shows_hud = false;
	}

	bool MenuSharesKeys()
	{
		return menu.HasPointerKey();
	}

	int MenuUses()
	{
		return menu_uses;
	}

	void OpenPresets()
	{
		presets = std::make_unique<PinPresets>(plugin_folder / "menus.txt");
	}

	void CloseMenu()
	{
		menu.Close();
	}

	void MoveMenuPointer(cl_enginefunc_t& client, const Vec3& turned)
	{
		// The plugin system moves that one.
		if (shared_pointer || pointer_refused)
			return;
		const auto setting = [&](const char* name) { return client.pfnGetCvarFloat(const_cast<char*>(name)); };
		const float x = setting("m_yaw") * setting("sensitivity"), y = setting("m_pitch") * setting("sensitivity");
		const float speed = Number(cvars.menu_speed, 0.05f, 20);
		if (x == 0 || y == 0)
			return;
		const float right = -std::remainder(turned.y, 360.0f) / x * speed, down = turned.x / y * speed;
		constexpr float LEAST = 0.1f; // Less isn't from the mouse.
		const usage::Doing by(usage::DRAGGING);
		if (menu.IsOpen() && std::hypot(right, down) > LEAST)
			++menu_uses;
		menu.MoveMouse(right, down);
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
			std::map<int, double> pressed; // When, for keys that are held down.
			bool shift = false;
			std::string last_click = "none";
			int turn_key = 0; // The player holds it to turn the camera.

			// Returns false if the key isn't for that.
			bool PressTurn(int key)
			{
				if (!menu.IsTurnKey(key) || menu.Typing())
					return false;
				if (turn_key == key && control::Turning())
					return true;
				turn_key = key;
				usage::Button(MenuAction::HOLD_TURN, "key");
				control::mouse_started = false;
				const auto text = control::StartTurning();
				if (!text.empty())
					menu.IsOpen() ? menu.Tell(text) : Tell(text);
				return true;
			}

			// The system repeats keys that are held down, which is only useful for moving in the menu and for typing.
			bool Repeated(int key)
			{
				constexpr double LONGEST_REPEAT = 1;
				const int moving[] = { K_UPARROW, K_DOWNARROW, K_LEFTARROW, K_RIGHTARROW, K_PGUP, K_PGDN, K_KP_UPARROW, K_KP_DOWNARROW,
					K_KP_LEFTARROW, K_KP_RIGHTARROW, K_KP_PGUP, K_KP_PGDN, K_MWHEELUP, K_MWHEELDOWN };
				const double now = Now();
				const auto before = pressed.find(key);
				const bool repeated = before != pressed.end() && now - before->second < LONGEST_REPEAT;
				pressed[key] = now;
				return repeated && !menu.Typing() && std::find(std::begin(moving), std::end(moving), key) == std::end(moving);
			}

			bool ConsoleOpen()
			{
				const auto client = game->Client();
				return client && client->Con_IsVisible();
			}
		}

		std::string LastClick()
		{
			return last_click;
		}

		void Give(int key, bool closes)
		{
			++menu_uses;
			const usage::Doing by("the menu with " + (key == K_MOUSE1 ? "a left click" : key == K_MOUSE1 + 1 ? "a right click" : "the key " + KeyName(key)));
			if (click::Holds() && (key == K_MWHEELUP || key == K_MWHEELDOWN))
				click::Wheel(key == K_MWHEELUP ? 1 : -1);
			else if (closes && !menu.Typing())
				menu.Close();
			else
				menu.KeyDown(key, shift);
		}

		void Release(int key)
		{
			if (key == K_MOUSE1)
				click::Release();
			const usage::Doing by("the menu, when a key or button was let go");
			menu.KeyUp(key);
			pressed.erase(key);
			if (key == turn_key) {
				turn_key = 0;
				control::StopTurning();
			}
			if (!menu.IsPointerKey(key) && key != pointer_key)
				return;
			pointer_down = false;
			if (!pointer_stays)
				StopPointer();
		}

		bool ForMenu(int key)
		{
			// Names and new keys can have any key.
			if (!MenuOpen())
				return false;
			// With the shared pointer, the player still walks while the menu is open, like in the menus of other plugins.
			if (menu.Typing() || menu.mouse_when_open)
				return menu.Typing() || IsFixed(key);
			return !menu.HasPointerKey() || (pointer_key && IsFixed(key));
		}

		bool Closes(int key)
		{
			const auto opens = [name = KeyName(key)](MenuTab tab) { return !name.empty() && SameName(name, menu_actions.OpenKey(tab)); };
			// The key for another tab shows it first.
			const bool any = opens(MenuTab::CAMERAS) || opens(MenuTab::PATH) || opens(MenuTab::DEMOS) || opens(MenuTab::SAVES) || opens(MenuTab::OPTIONS);
			return opens(LAST_TAB) || (any ? opens(menu.Tab()) : key == opened_with);
		}

		bool Take(int key, int down)
		{
			if (key == K_SHIFT)
				shift = down != 0;
			if (down && key == K_MOUSE1)
				last_click = ForMenu(key) ? "the open menu" : "the game";
			if (!down) {
				Release(key);
				return taken.erase(key) != 0;
			}
			if (key == K_ESCAPE && pick::Active() && !ConsoleOpen()) {
				pick::Stop();
				taken.insert(key);
				// While it's held, the menu that comes back shouldn't close.
				pressed[key] = Now();
				return true;
			}
			if (key == K_ESCAPE && pointer_stays && !menu.Typing() && !ConsoleOpen()) {
				StopPointer();
				taken.insert(key);
				return true;
			}
			// The system repeats Esc if it's still held after it removed a key. Only that one, because the game can miss that
			// another key or a mouse button is up, and then the next press would do nothing.
			if (key == K_ESCAPE && !ForMenu(key) && taken.count(key))
				return true;
			if (!ForMenu(key) || ConsoleOpen()) {
				last = key;
				last_time = Now();
				pressed[key] = Now();
				// If the menu had this key before and nobody saw that it's up, the game still has to see that after this one.
				taken.erase(key);
				return false;
			}
			if (key == '`' || key == '~') {
				CloseMenu();
				return false;
			}
			taken.insert(key);
			// There's no console now, so the mouse is for the menu.
			control::in_game = true;
			// The pointer is also useful while the player types, but not with a key that is a letter.
			if (menu.Typing() && !menu.ChoosingKey() && (key < ' ' || key >= K_BACKSPACE) && PressPointer(key))
				return true;
			if (PressTurn(key))
				return true;
			if (Repeated(key))
				return true;
			Give(key, Closes(key));
			return true;
		}
	}

	namespace
	{
		bool OpenMenu()
		{
			if (LoadedMap().empty())
				return false;
			if (KeysOff() || PluginHidden()) {
				Print(KeysOff() ? "The menu needs the keybinds of plugins. Turn them on with bxt_plugins_keys 1."
					: "The camera plugin is hidden. Show it with bxt_plugins_hud camera 1, or with bxt_plugins_hud all 1 if all plugins are hidden.");
				return false;
			}
			const bool console = menu_keys::ConsoleOpen();
			if (console)
				Print("Close the console to use the menu. To open it with a key: bind F8 bxt_camera_menu");
			// The same key also closes it.
			opened_with = !console && Now() - menu_keys::last_time < menu_keys::SAME_MOMENT ? menu_keys::last : 0;
			control::mouse_started = false;
			menu_frames = 0;
			++menu_uses;
			UpdateSettings();
			menu.mouse_when_open = HasSharedMenus();
			menu.Open();
			SyncBar();
			// This closes the menu of another plugin.
			if (HasSharedMenus() && !shared_pointer)
				shared_pointer = api->mouse_show(plugin, 0) != 0;
			SyncPointer();
			return true;
		}
	}

	namespace menu_keys
	{
		namespace
		{
			bool ScrollKeyHeld()
			{
				return std::any_of(pressed.begin(), pressed.end(), [](const auto& key) { return menu.IsScrollKey(key.first); });
			}

			// The distance of a camera that moves behind something, and the zoom of others.
			bool Scroll(int direction)
			{
				if (freecam::Flies()) {
					RunCommand(direction > 0 ? ZoomInCommand : ZoomOutCommand);
					ShowNotice("Field of view: " + NumberText(freecam::camera->fov));
					return true;
				}
				const auto placed = Selected();
				if (!placed || !Enabled(cvars.show))
					return false;
				const bool behind = placed->follow.mode == Follow::Mode::BEHIND;
				constexpr float STEP = 10, MOST = 1000;
				const auto cvar = behind ? cvars.follow_distance : cvars.fov;
				const float step = behind ? STEP : Number(cvars.fov_step, 0.1f, MAX_FOV);
				const float value = Number(cvar, behind ? 0 : MIN_FOV, behind ? MOST : MAX_FOV) - direction * step;
				SetNumber(cvar, std::min(std::max(value, behind ? 0 : MIN_FOV), behind ? MOST : MAX_FOV));
				UpdateSettings();
				ShowNotice((behind ? "Distance: " : "Field of view: ") + NumberText(api->cvar_float(plugin, cvar)));
				return true;
			}

		}

		namespace
		{
			// Returns false if the key isn't for that. The player can still walk.
			bool PressPick(int key)
			{
				if (key == K_MOUSE1) {
					last_click = "picking an entity";
					const auto text = pick::Choose();
					if (text.empty())
						return true;
					usage::Other("Picking an entity with the pointer");
					Tell(text);
					pick::Stop();
				} else if (key == K_MOUSE1 + 1) {
					pick::Stop();
				} else if (key == K_MWHEELUP || key == K_MWHEELDOWN) {
					pick::Step(key == K_MWHEELUP ? -1 : 1);
				} else {
					return menu.IsPointerKey(key);
				}
				return true;
			}
		}

		bool PressInGame(int key, const char* binding)
		{
			if (Map().empty())
				return false;
			if (pick::Active() && PressPick(key))
				return true;
			if (click::Holds() && (key == K_MWHEELUP || key == K_MWHEELDOWN)) {
				click::Wheel(key == K_MWHEELUP ? 1 : -1);
				return true;
			}
			const bool open = MenuOpen(), detached = menu.Detached() && !PluginHidden(), all = Enabled(cvars.game_keys);
			// The open menu has the shared pointer all the time, as if the player held the key for it.
			const bool has_pointer = pointer_key || (open && menu.mouse_when_open);
			const bool shares = menu.HasPointerKey() || (open && menu.mouse_when_open);
			if ((open || detached || all || (view->HasGrid() && !PluginHidden())) && PressPointer(key))
				return true;
			const usage::Doing by(MenuOpen() ? "the menu with " + KeyName(key) : "a pinned menu or a key of the menu with " + KeyName(key));
			if (key == K_MOUSE1 + 1 && pointer_key && MenuHasMouse()) {
				// Where there's nothing for it, it keeps the pointer.
				const bool keeps = !menu.RightClick();
				if (keeps) usage::Other("Keeping the pointer with a right click");
				if (keeps)
					pointer_stays = true;
				return true;
			}
			if (MenuHasMouse() && PressTurn(key))
				return true;
			const bool wheel = key == K_MWHEELUP || key == K_MWHEELDOWN;
			if ((key == K_MOUSE1 || (wheel && (menu.PointsAtDemos() || menu.Busy()))) && !open && MenuHasMouse()) {
				if (key == K_MOUSE1)
					last_click = "the pinned buttons, " + menu.PointedButton();
				menu.KeyDown(key, false);
				return true;
			}
			if (wheel && ScrollKeyHeld() && Scroll(key == K_MWHEELUP ? 1 : -1)) {
				usage::Button(MenuAction::SCROLL, "key");
				return true;
			}
			const auto name = KeyName(key);
			for (int i = 0; i <= TAB_COUNT && !name.empty(); ++i)
				if (SameName(name, OwnOpenKey(static_cast<MenuTab>(i)))) {
					static_cast<MenuTab>(i) == LAST_TAB ? LastMenuCommand(nullptr, 0, nullptr, nullptr) : OpenTab(static_cast<MenuTab>(i));
					return true;
				}
			const std::string bound = binding ? binding : "";
			// The keys work without the pointer in a demo, but not the ones that are for what it points at.
			const bool needs_pointer = shares && !has_pointer && (!game->PlayingDemo() || IsFixed(key));
			if ((!open && !all && !detached) || needs_pointer || (shares && has_pointer ? IsForWalking(bound) : IsForPlayer(bound))
				|| std::find(std::begin(OPEN_COMMANDS), std::end(OPEN_COMMANDS), bound) != std::end(OPEN_COMMANDS))
				return false;
			if (open) {
				if (!menu.Uses(key))
					return false;
				Give(key, false);
				return true;
			}
			// The ones that the player sees come first. They also work without a HUD, for showing it again.
			auto action = detached ? menu.DetachedAction(key, game->PlayingDemo()) : MenuAction::NONE;
			if (action == MenuAction::NONE && all)
				action = menu.GameAction(key, game->PlayingDemo());
			if (action == MenuAction::NONE)
				return false;
			usage::Button(action, "key");
			RunInGame(action);
			return true;
		}
	}

	// The plugin system keeps the mouse buttons, the wheel and Esc from the game while this plugin has the shared pointer, and
	// then Key_Event() doesn't see them either. All other keys still come there.
	void BXT_CALL MenuKey(bxt_plugin*, const char* name, void*)
	{
		const std::string text(name);
		const int key = text == "escape" ? K_ESCAPE : text == "mwheelup" ? K_MWHEELUP : text == "mwheeldown" ? K_MWHEELDOWN
			: text.size() == 6 && !text.compare(0, 5, "mouse") && text[5] >= '1' && text[5] <= '5' ? K_MOUSE1 + text[5] - '1' : 0;
		if (!key)
			return;
		const bool down = api->key_down(plugin) != 0;
		if (down && KeysOff())
			return;
		// A click is where the pointer is now, and not where it was in the last frame.
		float x = 0, y = 0;
		if (shared_pointer && api->menu_mouse(plugin, &x, &y))
			menu.PointAt(x, y);
		// For pinned things and for picking, the menu isn't open.
		if (menu_keys::Take(key, down) || (down && key != K_ESCAPE && menu_keys::PressInGame(key, "")))
			api->keep_key(plugin);
	}

	namespace
	{
		void RunInGame(MenuAction action)
		{
			std::string text;
			const bool stops = action == MenuAction::PLAY_FOLDER && menu_actions.Enabled(action);
			if (action == MenuAction::DETACH) {
				text = menu.Detach();
			} else if (action == MenuAction::DETACH_CONTROLS) {
				text = menu.DetachControls();
			} else if (action == MenuAction::DETACH_DEMOS) {
				text = menu.DetachDemos();
			} else if (action == MenuAction::RENAME_DEMO) {
				if (OpenMenu())
					menu.OpenFor(action);
				opened_with = 0;
			} else if (action >= MenuAction::PLAY && menu.DemosDetached()) {
				text = menu.RunDemo(action);
			} else if (action == MenuAction::OPTIONS || action == MenuAction::SEARCH || action == MenuAction::LOAD_SAVE || (action == MenuAction::SAVE_NEW && menu_actions.Enabled(action)) || action == MenuAction::AUTO || action == MenuAction::PLAY || (action == MenuAction::PLAY_FOLDER && !stops)
				|| ((action == MenuAction::ADD || action == MenuAction::RENAME) && menu_actions.Enabled(action))) {
				if (OpenMenu())
					menu.OpenFor(action);
				// Another press is for the menu.
				opened_with = 0;
			} else if (!menu_actions.Enabled(action)) {
				text = action == MenuAction::UNDO ? "There's nothing to undo." : Selected() && (action == MenuAction::NEXT || action == MenuAction::PREVIOUS) ? "There's only one camera on this map."
					: Selected() && action == MenuAction::GRID ? "The grid needs two cameras on this map."
					: Selected() && action == MenuAction::TURN ? "Only a camera that moves behind something can be turned like that." : Selected() ? "The campath of this camera needs more points for that." : "There's no camera on this map.";
			} else {
				text = action == MenuAction::CONTROL ? RunCommand(ControlCommand)
					: action == MenuAction::FREECAM ? RunCommand(freecam::Command) : menu_actions.Run(action);
			}
			if (!text.empty())
				Tell(text);
		}
	}

	bool ClosesMenu(const std::string& command)
	{
		return command == OPEN_COMMANDS[static_cast<int>(menu.Tab())] || command == OPEN_COMMANDS[TAB_COUNT];
	}

	namespace
	{
		void OpenTab(MenuTab tab)
		{
			// The detached buttons only change their tab. If they already have it, or with the key for the pointer, it's for the whole menu.
			const bool buttons = !menu.IsOpen() && menu.ButtonTab() != tab && (tab == MenuTab::CAMERAS || tab == MenuTab::PATH) && menu.TabDetached() && menu.HasPointerKey() && !pointer_key
				&& !NoHud();
			if (buttons)
				menu.ShowTab(tab);
			else if (menu.IsOpen() && menu.Tab() == tab)
				menu.Close();
			else if (menu.IsOpen() || OpenMenu())
				menu.ShowTab(tab);
		}
	}

	void BXT_CALL MenuCommand(bxt_plugin*, int, const char* const*, void*)
	{
		OpenTab(MenuTab::CAMERAS);
	}

	void BXT_CALL PathMenuCommand(bxt_plugin*, int, const char* const*, void*)
	{
		OpenTab(MenuTab::PATH);
	}

	void BXT_CALL DemoMenuCommand(bxt_plugin*, int, const char* const*, void*)
	{
		OpenTab(MenuTab::DEMOS);
	}

	void BXT_CALL SavesMenuCommand(bxt_plugin*, int, const char* const*, void*)
	{
		OpenTab(MenuTab::SAVES);
	}

	void BXT_CALL OptionsMenuCommand(bxt_plugin*, int, const char* const*, void*)
	{
		OpenTab(MenuTab::OPTIONS);
	}

	void BXT_CALL LastMenuCommand(bxt_plugin*, int, const char* const*, void*)
	{
		if (menu.IsOpen())
			menu.Close();
		else if (OpenMenu())
			menu.OpenLast();
	}

	void BXT_CALL GuideCommand(bxt_plugin*, int, const char* const*, void*)
	{
		if (LoadedMap().empty())
			return;
		// The question also counts as not started.
		const bool runs = menu_actions.GuideStep() > 0;
		runs ? menu.EndGuide() : menu.StartGuide();
		Print(runs ? "The guide is closed. bxt_camera_guide starts it again." : "The guide is on your screen. bxt_camera_guide closes it.");
	}

	void BXT_CALL FfmpegCommand(bxt_plugin*, int, const char* const*, void*)
	{
		Print(menu_actions.AnswerFfmpeg(MenuActions::Ffmpeg::PAGE));
		Print("Download ffmpeg-release-essentials.zip there, and copy only ffmpeg.exe from its folder bin to " + plugin_folder.u8string());
	}

	void AskForFfmpeg()
	{
		// Once is enough until the game starts again.
		static bool asked = false;
		if (!std::exchange(asked, true))
			menu.AskForFfmpeg();
	}

	void BXT_CALL HelpCommand(bxt_plugin*, int, const char* const*, void*)
	{
		const struct { const char* name; const char* text; } COMMANDS[] = {
			{ "bxt_camera_menu", "the menu, with all cameras and options" },
			{ "bxt_camera_demo_menu", "the menu with your demos" },
			{ "bxt_camera_place", "puts a camera where you are" },
			{ "bxt_camera_freecam", "flies a camera around, and the same again stops it" },
			{ "bxt_camera_switch", "your view or the camera's view on the whole screen" },
			{ "bxt_camera_record", "records a video, and the same again stops it" },
			{ "bxt_camera_hud", "hides or shows your HUD" },
			{ "bxt_camera_undo", "takes back your last change to the cameras" },
			{ "bxt_camera_guide", "shows you the most important things while you try them" },
		};
		constexpr size_t WIDTH = 23;
		Print("The most important commands:");
		std::string menu_key;
		for (const auto& command : COMMANDS) {
			const auto open = std::find(std::begin(OPEN_COMMANDS), std::end(OPEN_COMMANDS), std::string(command.name));
			const auto client = game->Client();
			const auto found = client ? client->Key_LookupBinding(command.name) : nullptr;
			const std::string key = open != std::end(OPEN_COMMANDS) ? menu_actions.OpenKey(static_cast<MenuTab>(open - std::begin(OPEN_COMMANDS))) : found ? found : "";
			if (std::string(command.name) == OPEN_COMMANDS[0])
				menu_key = key;
			std::string name = command.name;
			name.resize(WIDTH, ' ');
			Print("  " + name + command.text + (key.empty() ? "" : " (" + key + ")"));
		}
		const auto turn = menu.HowToTurn();
		if (!turn.empty())
			Print("To turn a camera while you use the menus, " + turn + ".");
		Print(menu_key.empty() ? "The menu needs a keybind: bind F8 bxt_camera_menu" : "Press " + menu_key + " for the menu. Everything else is in there.");
	}

	void DrawMenu(const bxt_screen& screen, const Area& picture)
	{
		menu_frames = 0;
		bxt_menu_look look;
		const bool shared = ReadLook(look);
		SyncPointer();
		// What is about places in the level is in pixels, and the menus are in their own units.
		GameCanvas canvas(screen);
		canvas.own_pointer = !shared_pointer && !pointer_refused;
		if (pick::Active()) {
			pick::Draw(canvas);
			menu.DrawPointer(canvas);
			return;
		}
		click::Draw(canvas);
		if (!menu.IsOpen() && NoHud())
			return;
		const auto draw = [&](Canvas& menus, const Area& avoid) {
			menu.Draw(menus, menu.IsOpen() && avoid.width > 0 ? &avoid : nullptr);
		};
		if (!shared) {
			draw(canvas, picture);
		} else if (api->menu_begin(plugin)) {
			UseLook(look);
			MenuCanvas menus(look);
			const auto unit = [](int pixels) { return static_cast<int>(pixels / menu_scale); };
			draw(menus, { unit(picture.x), unit(picture.y), unit(picture.width), unit(picture.height) });
			api->menu_end(plugin);
		}
	}

	void DrawInfo(const bxt_screen& screen, const Area& picture, int top, std::vector<std::string> lines)
	{
		constexpr double NOTICE_SECONDS = 3;
		const bool menus = menu.IsOpen() || !NoHud();
		if (!menu.IsOpen() && menus && Now() - notice_time < NOTICE_SECONDS)
			lines.push_back(notice);
		if (lines.empty())
			return;

		GameCanvas canvas(screen);
		// A big picture is everywhere, so the text is on it then.
		const bool avoids_picture = picture.width > 0 && picture.width <= screen.width / 2;
		const auto free = [&](const Area& place) {
			const Area text{ place.x - MARGIN / 2, place.y, place.width + MARGIN, place.height };
			const Area units{ static_cast<int>(text.x / menu_scale), static_cast<int>(text.y / menu_scale), static_cast<int>(text.width / menu_scale),
				static_cast<int>(text.height / menu_scale) };
			return !(menus && menu.Covers(units)) && !(avoids_picture && Shared(text, picture) > 0);
		};
		std::vector<std::string> split;
		Area place;
		const auto fold = [&](int widest) {
			split.clear();
			for (const auto& line : lines)
				for (auto& part : SplitText(canvas, line, widest))
					split.push_back(std::move(part));
			place = { 0, top, 0, static_cast<int>(split.size()) * screen.line_height };
			for (const auto& line : split)
				place.width = std::max(place.width, canvas.TextWidth(line));
			place.x = (screen.width - place.width) / 2;
		};
		const int step = std::max(screen.line_height / 2, 4);
		// At the top, in the middle or next to what's in the way there.
		const auto find_beside = [&] {
			const auto middle = place;
			for (int away = 0; middle.x - away >= MARGIN; away += step)
				for (const int x : { middle.x - away, middle.x + away }) {
					place.x = x;
					if (free(place))
						return true;
				}
			place = middle;
			return false;
		};
		// Below it, but not on the crosshair and not as far down as the health.
		const auto find_below = [&] {
			const auto highest = place;
			for (; place.y + place.height <= screen.height * 5 / 6; place.y += step) {
				const bool on_crosshair = place.y < screen.height / 2 + 2 * MARGIN && place.y + place.height > screen.height / 2 - 2 * MARGIN;
				if (!on_crosshair && free(place))
					return true;
			}
			place = highest;
			return false;
		};
		fold(screen.width / 2);
		if (!find_beside()) {
			fold(screen.width / 3);
			if (!find_beside()) {
				fold(screen.width / 2);
				find_below();
			}
		}
		for (size_t i = 0; i < split.size(); ++i)
			api->draw_text(plugin, place.x + (place.width - canvas.TextWidth(split[i])) / 2, place.y + static_cast<int>(i) * screen.line_height,
				split[i].c_str(), nullptr);
	}

	namespace
	{
		void UpdatePicking()
		{
			static bool on = false;
			if (pick::Starts() && pick::Possible()) {
				// A command can also start it again.
				reopens = menu.IsOpen() || (on && reopens);
				menu.Close();
				StopPointer();
				bxt_screen screen;
				api->screen(plugin, &screen);
				pick::Begin();
				menu.PointAtScreen(static_cast<int>(screen.width / menu_scale), static_cast<int>(screen.height / menu_scale));
				control::mouse_started = false;
				on = true;
			}
			// The player can also open the menu in the meantime.
			if ((pick::Active() || pick::Starts()) && (!pick::Possible() || menu.IsOpen()))
				pick::Stop();
			if (pick::Active() || !std::exchange(on, false))
				return;
			menu.Point(false);
			if (!std::exchange(reopens, false) || menu.IsOpen() || !pick::Possible())
				return;
			// The last click isn't a key that opened it.
			const auto same = opened_with;
			if (OpenMenu())
				menu.OpenLast();
			opened_with = same;
			menu.Tell(Now() - notice_time < 0.5 ? notice : "Nothing was picked, so the camera does what it did before.");
		}
	}

	void UpdateMenu()
	{
		TakeOpenKeys();
		if (KeysOff() || PluginHidden()) {
			menu.Close();
			if (pointer_key)
				StopPointer();
		}
		// The keys and the mouse are for the player again.
		if (KeysOff())
			control::Stop();
		if (menu.AsksForFfmpeg() && (HasFfmpeg() || !Enabled(cvars.record_ffmpeg)))
			menu.ForgetFfmpeg();
		UpdatePicking();
		SyncPointer();
		for (const auto& text : { click::Update(), UpdateAiming() })
			if (!text.empty())
				menu.IsOpen() ? menu.Tell(text) : Tell(text);
		// Nothing is left to click, or the player chose another key for it.
		const bool shown = menu.IsOpen() || ((menu.Detached() || view->HasGrid()) && !NoHud());
		if (control::Held() && !MenuHasMouse())
			control::StopTurning();
		if (pointer_key && ((pointer_stays && !shown) || !menu.IsPointerKey(pointer_key)))
			StopPointer();
		// Without a HUD, for example in the main menu, it can't have the keys.
		// Demos also have none while they load the next level, but then it stays.
		if (menu.IsOpen() && !game->PlayingDemo() && !demo::Moving() && ++menu_frames > 30)
			menu.Close();
	}
}
