// A menu for saving and loading presets of settings, plugins and key binds.

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <deque>
#include <filesystem>
#include <fstream>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <utility>

#include <bxt_plugin.h>
#include <hlsdk.hpp>
#include "HLSDK/common/cvardef.h"
#include "HLSDK/public/keydefs.h"

#include "binds.hpp"
#include "draw.hpp"
#include "menu.hpp"
#include "presets.hpp"

#ifndef _WIN32
#include <dlfcn.h>
#endif

using namespace presets;

namespace
{
	#ifdef _WIN32
	constexpr char LIBRARY[] = "plugin.dll";
	#else
	constexpr char LIBRARY[] = "plugin.so";
	#endif

	const bxt_api* api;
	bxt_plugin* plugin;

	struct
	{
		bxt_cvar* plugin_settings;
		bxt_cvar* exclude;
		bxt_cvar* mouse_speed;
		bxt_cvar* restore;
	} cvars;

	void Print(const std::string& text)
	{
		api->print(plugin, (text + '\n').c_str());
	}

	std::string Text(bxt_cvar* cvar)
	{
		std::string text(api->cvar_string(plugin, cvar, nullptr, 0) + 1, '\0');
		api->cvar_string(plugin, cvar, &text[0], text.size());
		text.pop_back();
		return text;
	}

	cl_enginefunc_t* Client()
	{
		return static_cast<cl_enginefunc_t*>(api->get_interface(plugin, "cl_enginefuncs"));
	}

	bool PlayingDemo()
	{
		const auto client = Client();
		return client && client->pDemoAPI->IsPlayingback();
	}

	// The library that has this address, or null if it isn't in one.
	const void* Library(const void* address)
	{
		#ifdef _WIN32
		MEMORY_BASIC_INFORMATION info;
		return VirtualQuery(address, &info, sizeof(info)) && info.Type == MEM_IMAGE ? info.AllocationBase : nullptr;
		#else
		Dl_info info = {};
		return dladdr(const_cast<void*>(address), &info) ? info.dli_fbase : nullptr;
		#endif
	}

	// The folder of the plugin.
	std::filesystem::path Folder()
	{
		#ifdef _WIN32
		HMODULE module = nullptr;
		GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
			reinterpret_cast<LPCWSTR>(&Folder), &module);
		std::wstring path(32768, L'\0');
		path.resize(GetModuleFileNameW(module, &path[0], static_cast<DWORD>(path.size())));
		return std::filesystem::path(path).parent_path();
		#else
		Dl_info info = {};
		dladdr(reinterpret_cast<void*>(&Folder), &info);
		return std::filesystem::absolute(info.dli_fname ? info.dli_fname : "").parent_path();
		#endif
	}

	// What the game has now.
	namespace current
	{
		struct GameMemory : Memory
		{
			bool Read(const void* address, void* out, size_t size) override
			{
				return api->read_memory(plugin, address, out, size) != 0;
			}
		};

		bool ReadSettings(Preset& preset)
		{
			const auto first = static_cast<cvar_t**>(api->get_interface(plugin, "engine:cvar_vars"));
			if (!first || !*first)
				return false;
			const auto bxt = Library(reinterpret_cast<const void*>(api->print));
			const auto plugin_settings = Text(cvars.plugin_settings);
			// The ones of this plugin would change what the next preset includes.
			const auto exclude = Text(cvars.exclude) + " bxt_presets*";
			for (auto cvar = *first; cvar; cvar = cvar->next) {
				if (!cvar->name || !cvar->string || Matches(cvar->name, exclude))
					continue;
				// The names of Bunnymod XT's own variables are in its library, and plugins can't have those.
				if (bxt && Library(cvar->name) == bxt)
					preset.parts[BXT_SETTINGS][cvar->name] = cvar->string;
				else if (Matches(cvar->name, plugin_settings))
					preset.parts[PLUGIN_SETTINGS][cvar->name] = cvar->string;
			}
			return true;
		}

		// For presets that were edited, all other variables of the game are also there.
		void AddOther(const Preset& wanted, Preset& preset)
		{
			const auto client = Client();
			if (!client)
				return;
			for (const auto part : { BXT_SETTINGS, PLUGIN_SETTINGS })
				for (const auto& setting : wanted.parts[part])
					if (!preset.FindSetting(setting.first))
						if (const auto cvar = client->pfnGetCvarPointer(setting.first.c_str()))
							preset.parts[part][setting.first] = cvar->string;
		}

		using PluginNames = std::set<std::string, IgnoreCase>;

		// Reads a list from the settings of Bunnymod XT, where the names of plugins don't have any special letters.
		// Returns false if it isn't there.
		bool ReadNames(const std::string& text, const std::string& key, PluginNames& names)
		{
			auto at = text.find('"' + key + '"');
			at = at == std::string::npos ? at : text.find('[', at);
			const auto end = at == std::string::npos ? at : text.find(']', at);
			if (end == std::string::npos)
				return false;
			while ((at = text.find('"', at)) < end) {
				const auto close = text.find('"', at + 1);
				names.insert(text.substr(at + 1, close - at - 1));
				at = close + 1;
			}
			return true;
		}

		// The plugins in bxt_plugins, and whether the player has loaded them.
		void ReadPlugins(Preset& preset)
		{
			const auto own = Folder();
			std::ifstream file(own.parent_path() / "settings.json");
			std::stringstream stream;
			stream << file.rdbuf();
			PluginNames loaded;
			if (!ReadNames(stream.str(), "loaded", loaded))
				return;

			std::error_code error;
			for (std::filesystem::directory_iterator it(own.parent_path(), error), last; !error && it != last; it.increment(error)) {
				const auto name = it->path().filename().u8string();
				// Unloading this plugin would stop the loading.
				if (it->path().filename() == own.filename())
					continue;
				std::error_code ignored;
				const bool is_plugin = std::filesystem::exists(it->path() / "main.lua", ignored)
					|| std::filesystem::exists(it->path() / LIBRARY, ignored);
				if (is_plugin)
					preset.parts[PLUGINS][name] = loaded.count(name) ? "1" : "0";
			}
		}

		bool ReadKeys(Preset& preset)
		{
			const auto client = Client();
			GameMemory memory;
			return client && ReadBinds(memory, client->Key_LookupBinding, preset.parts[BINDS]);
		}

		struct State
		{
			Preset preset;
			bool settings, binds;
		};

		State Read()
		{
			State state;
			state.settings = ReadSettings(state.preset);
			ReadPlugins(state.preset);
			state.binds = ReadKeys(state.preset);
			return state;
		}
	}

	std::string Count(size_t count, const char* one, const char* many)
	{
		return std::to_string(count) + ' ' + (count == 1 ? one : many);
	}

	std::string Join(const std::vector<std::string>& texts, const char* separator)
	{
		std::string joined;
		for (const auto& text : texts)
			joined += (joined.empty() ? "" : separator) + text;
		return joined;
	}

	std::unique_ptr<Files> files;

	// The presets that were loaded last. It can be several, because one with only key binds doesn't replace the settings
	// of the one before it.
	namespace last
	{
		using Names = std::vector<std::string>;

		Names names;

		std::filesystem::path Path()
		{
			return Folder() / "last.txt";
		}

		void Write(const Names& written)
		{
			std::ofstream file(Path());
			for (const auto& name : written)
				file << name << '\n';
		}

		Names Read()
		{
			Names found;
			std::ifstream file(Path());
			for (std::string name; std::getline(file, name);)
				if (Files::ValidName(name))
					found.push_back(name);
			return found;
		}

		// An empty name removes it.
		void Replace(Names& changed, const std::string& from, const std::string& to)
		{
			for (auto name = changed.begin(); name != changed.end();) {
				if (!SameName(*name, from)) {
					++name;
				} else if (to.empty()) {
					name = changed.erase(name);
				} else {
					*name++ = to;
				}
			}
		}
	}

	// Changes the game's settings over several frames, because the console can't take too much at once, and because
	// plugins have to be loaded before their settings.
	namespace loading
	{
		// Less than the smallest console buffer, together with what else is there.
		constexpr size_t FRAME_SIZE = 1024;

		enum class Step { NONE, PLUGINS, SETTINGS };
		Step step = Step::NONE;
		Preset wanted;
		std::string done; // What to say in the end.
		std::deque<std::string> commands;
		size_t changes = 0;
		// Bunnymod XT can wait before it loads a plugin, while others are still being unloaded.
		constexpr std::chrono::milliseconds PLUGIN_TIME(200);
		std::chrono::steady_clock::time_point plugins_ready;
		std::vector<std::string> notes;

		bool has_undo = false;
		Preset undo;
		last::Names undo_names, wanted_names;

		void Add(const std::vector<std::string>& added)
		{
			commands.insert(commands.end(), added.begin(), added.end());
			changes += added.size();
		}

		void Start(const Preset& preset, const std::string& text, std::vector<std::string> first_notes, last::Names names)
		{
			undo_names = std::exchange(last::names, {});
			wanted_names = std::move(names);
			// If this crashes the game, it isn't loaded again at the next start.
			last::Write({});
			auto now = current::Read();
			current::AddOther(preset, now.preset);
			undo = UndoFor(now.preset, preset);
			has_undo = undo.Included() != 0;
			wanted = preset;
			done = text;
			notes = std::move(first_notes);
			if (!now.binds && !preset.parts[BINDS].empty())
				notes.push_back("Undo won't bring back your key binds in this version of the game.");
			changes = 0;
			Add(PluginChanges(now.preset, preset));
			step = Step::PLUGINS;
		}

		// Returns true when everything is done.
		bool Frame(Actions::Result& result)
		{
			if (step == Step::NONE)
				return false;
			if (!commands.empty()) {
				for (size_t size = 0; !commands.empty(); commands.pop_front()) {
					size += commands.front().size() + 1;
					if (size > FRAME_SIZE && size != commands.front().size() + 1)
						break;
					api->run(plugin, commands.front().c_str());
				}
				if (step == Step::PLUGINS)
					plugins_ready = std::chrono::steady_clock::now() + PLUGIN_TIME;
				// The console runs them before the next frame.
				return false;
			}

			if (step == Step::PLUGINS) {
				if (std::chrono::steady_clock::now() < plugins_ready)
					return false;
				auto now = current::Read().preset;
				current::AddOther(wanted, now);
				const auto client = Client();
				// Without the binds, at least keep the key of the menu.
				if (now.parts[BINDS].empty() && client)
					if (const auto key = client->Key_LookupBinding("bxt_presets"))
						now.parts[BINDS][KeyName(KeyNumber(key))] = "bxt_presets";
				std::vector<std::string> missing;
				Add(SettingChanges(now, wanted, missing));
				if (!missing.empty())
					notes.push_back(Count(missing.size(), "setting isn't", "settings aren't")
						+ " in the game now, for example " + missing.front() + ".");
				step = Step::SETTINGS;
				return false;
			}

			step = Step::NONE;
			last::names = wanted_names;
			last::Write(last::names);
			result = { true, done + " " + (changes ? Count(changes, "thing", "things") + " changed." : "Nothing had to change.") };
			if (!notes.empty())
				result.text += " " + Join(notes, " ");
			return true;
		}
	}

	struct PresetActions : Actions
	{
		std::vector<std::string> Names() override
		{
			return files->Names();
		}

		std::string Describe(const std::string& name) override
		{
			Preset preset;
			std::vector<int> wrong_lines;
			if (!files->Read(name, preset, wrong_lines))
				return "This preset can't be read.";
			const auto& parts = preset.parts;
			std::vector<std::string> texts;
			const auto add = [&](size_t count, const char* one, const char* many) {
				if (count)
					texts.push_back(Count(count, one, many));
			};
			add(parts[BXT_SETTINGS].size(), "BXT setting", "BXT settings");
			add(parts[PLUGIN_SETTINGS].size(), "plugin setting", "plugin settings");
			const auto loaded = std::count_if(parts[PLUGINS].begin(), parts[PLUGINS].end(), [](const auto& value) { return value.second == "1"; });
			if (!parts[PLUGINS].empty())
				texts.push_back(Count(loaded, "loaded plugin", "loaded plugins"));
			add(parts[BINDS].size(), "key bind", "key binds");
			if (texts.empty())
				return "This preset is empty.";

			auto now = current::Read().preset;
			current::AddOther(preset, now);
			std::vector<std::string> missing;
			const auto different = PluginChanges(now, preset).size() + SettingChanges(now, preset, missing).size();
			return Join(texts, ", ") + ". " + (different ? std::to_string(different) + " different from now." : "Same as now.");
		}

		unsigned Parts(const std::string& name) override
		{
			Preset preset;
			std::vector<int> wrong_lines;
			files->Read(name, preset, wrong_lines);
			return preset.Included();
		}

		bool CanUndo() override
		{
			return loading::has_undo && loading::step == loading::Step::NONE;
		}

		Result Load(const std::string& name) override
		{
			if (loading::step != loading::Step::NONE)
				return Busy();
			const auto found = files->Find(name);
			Preset preset;
			std::vector<int> wrong_lines;
			if (found.empty())
				return { false, "There's no preset with the name \"" + name + "\"." };
			if (!files->Read(found, preset, wrong_lines))
				return { false, "The preset \"" + found + "\" can't be read." };
			std::vector<std::string> notes;
			if (!wrong_lines.empty())
				notes.push_back("Line " + std::to_string(wrong_lines.front()) + " of its file isn't right"
					+ (wrong_lines.size() > 1 ? ", and " + std::to_string(wrong_lines.size() - 1) + " more." : "."));
			// The ones before it stay if they have something that this one doesn't.
			auto names = last::names;
			names.erase(std::remove_if(names.begin(), names.end(), [&](const std::string& other) {
				return SameName(other, found) || !(Parts(other) & ~preset.Included());
			}), names.end());
			names.push_back(found);
			loading::Start(preset, "Loaded \"" + found + "\".", notes, names);
			return { true, "Loading..." };
		}

		Result Undo() override
		{
			if (loading::step != loading::Step::NONE)
				return Busy();
			if (!loading::has_undo)
				return { false, "There's nothing to undo." };
			loading::Start(Preset(loading::undo), "Back to what you had. Undo again to return.", {}, last::Names(loading::undo_names));
			return { true, "Loading..." };
		}

		Result Save(const std::string& name, unsigned parts) override
		{
			if (loading::step != loading::Step::NONE)
				return Busy();
			auto now = current::Read();
			std::string note;
			if (!now.settings && (parts & (1u << BXT_SETTINGS | 1u << PLUGIN_SETTINGS)))
				note += " The settings couldn't be read in this version of the game.";
			if (!now.binds && (parts & 1u << BINDS))
				note += " Key binds couldn't be read in this version of the game, but you can add them to the file.";
			for (int part = 0; part < PART_COUNT; ++part)
				if (!(parts & 1u << part))
					now.preset.parts[part].clear();
			if (!now.preset.Included())
				return { false, "There's nothing to save." + note };

			const auto found = files->Find(name);
			std::vector<std::string> skipped;
			if (!files->Write(found.empty() ? name : found, now.preset, skipped))
				return { false, "The file couldn't be written in " + files->Folder().u8string() };
			if (!skipped.empty())
				note += " Left out " + Join(skipped, ", ") + ", because the console can't set the value.";
			return { true, "Saved \"" + (found.empty() ? name : found) + "\"." + note };
		}

		Result Rename(const std::string& from, const std::string& to) override
		{
			if (!files->Rename(from, to))
				return { false, "The file of \"" + from + "\" couldn't be renamed." };
			Replace(from, to);
			return { true, "Renamed \"" + from + "\" to \"" + to + "\"." };
		}

		Result Delete(const std::string& name) override
		{
			if (!files->Delete(name))
				return { false, "The file of \"" + name + "\" couldn't be deleted." };
			Replace(name, "");
			return { true, "Deleted \"" + name + "\"." };
		}

		bool LoadedLast(const std::string& name) override
		{
			return std::any_of(last::names.begin(), last::names.end(), [&](const auto& other) { return SameName(other, name); });
		}

		bool Restores() override
		{
			return api->cvar_float(plugin, cvars.restore) != 0;
		}

		void SetRestores(bool restores) override
		{
			api->cvar_set(plugin, cvars.restore, restores ? "1" : "0");
		}

		// Loads the presets from the last time together.
		void Restore()
		{
			last::Names names;
			Preset together;
			for (const auto& name : last::names) {
				Preset preset;
				std::vector<int> wrong_lines;
				if (!files->Read(name, preset, wrong_lines)) {
					Print("The preset \"" + name + "\" from the last time isn't there anymore.");
					continue;
				}
				names.push_back(name);
				for (int part = 0; part < PART_COUNT; ++part)
					for (const auto& value : preset.parts[part])
						together.parts[part][value.first] = value.second;
			}
			if (names.empty()) {
				last::names.clear();
				last::Write({});
				return;
			}
			loading::Start(together, "Restored \"" + Join(names, "\" and \"") + "\" from the last time.", {}, names);
		}

	private:
		static void Replace(const std::string& from, const std::string& to)
		{
			last::Replace(last::names, from, to);
			last::Replace(loading::undo_names, from, to);
			last::Replace(loading::wanted_names, from, to);
			if (loading::step == loading::Step::NONE)
				last::Write(last::names);
		}

		static Result Busy()
		{
			return { false, "The last preset is still loading." };
		}
	};

	PresetActions actions;
	Menu menu(actions);

	// The pointer moves with the player's view, because every version of the game reads the mouse in its own way. The
	// view is put back every frame, so it stays still.
	namespace mouse
	{
		// The game can't look further up or down than this, so there has to be room.
		constexpr float MAX_PITCH = 60;
		// A bigger turn in one frame is from the game, for example a teleporter.
		constexpr float MAX_TURN = 45;

		bool active = false;
		float view[3]; // What the player sees.
		float rest[3]; // Where the engine's angles are put back.

		void Take(const float angles[3])
		{
			std::copy(angles, angles + 3, view);
			std::copy(angles, angles + 3, rest);
			rest[0] = std::min(std::max(rest[0], -MAX_PITCH), MAX_PITCH);
		}

		void Stop()
		{
			const auto client = Client();
			if (active && client && !PlayingDemo())
				client->SetViewAngles(view);
			active = false;
		}

		void Frame(ref_params_t* params)
		{
			const auto client = Client();
			// The angles in a demo are from the demo.
			if (!menu.IsOpen() || !client || PlayingDemo()) {
				active = false;
				return;
			}
			float angles[3];
			client->GetViewAngles(angles);
			if (!active) {
				active = true;
				Take(angles);
			}
			float yaw = angles[1] - rest[1];
			yaw -= 360 * std::floor((yaw + 180) / 360);
			const float pitch = angles[0] - rest[0];
			if (std::abs(yaw) > MAX_TURN || std::abs(pitch) > MAX_TURN) {
				Take(angles);
			} else {
				const auto setting = [&](const char* name) { return client->pfnGetCvarFloat(const_cast<char*>(name)); };
				const float speed = api->cvar_float(plugin, cvars.mouse_speed);
				const float x = setting("m_yaw") * setting("sensitivity"), y = setting("m_pitch") * setting("sensitivity");
				if (x != 0 && y != 0)
					menu.MoveMouse(-yaw / x * speed, pitch / y * speed);
			}
			client->SetViewAngles(rest);
			std::copy(view, view + 3, &params->cl_viewangles[0]);
		}
	}

	// Frames since the menu was drawn. Without a HUD, for example in the main menu, it can't have the keys.
	int frames_not_drawn = 0;
	// Keys that the menu took, so the game doesn't see their releases either.
	std::set<int> taken;
	// The keys that open the menu.
	std::set<int> menu_keys;
	bool shift = false;

	void CloseMenu()
	{
		mouse::Stop();
		menu.Close();
	}

	// Why the player can't use the menu now, or nullptr. From plugin API 9, the player can turn off the keybinds of all
	// plugins and hide what they draw.
	const char* MenuIsOff()
	{
		if (api->version < 9)
			return nullptr;
		if (api->keys_off(plugin))
			return "The menu needs the keybinds of plugins. Turn them on with bxt_plugins_keys 1.";
		if (api->hud_hidden(plugin))
			return "The preset menu is hidden. Show it with bxt_plugins_hud presets 1, or with bxt_plugins_hud all 1 if all plugins are hidden.";
		return nullptr;
	}

	bool ConsoleOpen()
	{
		const auto client = Client();
		return client && client->Con_IsVisible();
	}

	void FindMenuKeys()
	{
		menu_keys.clear();
		Preset preset;
		if (current::ReadKeys(preset)) {
			for (const auto& bind : preset.parts[BINDS])
				if (SameName(bind.second, "bxt_presets"))
					menu_keys.insert(KeyNumber(bind.first));
		} else if (const auto client = Client()) {
			// This can also be a key for bxt_presets_load.
			if (const auto key = client->Key_LookupBinding("bxt_presets"))
				menu_keys.insert(KeyNumber(key));
		}
	}

	void GiveKey(int key, const char* binding)
	{
		// The key that opened the menu also closes it.
		if (!menu.Typing() && binding && SameName(binding, "bxt_presets"))
			CloseMenu();
		else
			menu.KeyDown(key, shift);
		if (!menu.IsOpen())
			CloseMenu();
	}

	void (__cdecl* next_Key_Event)(int, int);
	int (__cdecl* next_HUD_Key_Event)(int, int, const char*);
	void (__cdecl* next_V_CalcRefdef)(ref_params_t*);
	void (__cdecl* next_HUD_VidInit)();

	void __cdecl Key_Event(int key, int down)
	{
		if (key == K_SHIFT)
			shift = down != 0;
		if (!down) {
			if (!taken.erase(key))
				next_Key_Event(key, down);
			return;
		}
		if (!menu.IsOpen() || ConsoleOpen()) {
			next_Key_Event(key, down);
			return;
		}
		// The console opens over the menu.
		if (!menu.Typing() && (key == '`' || key == '~')) {
			CloseMenu();
			next_Key_Event(key, down);
			return;
		}
		taken.insert(key);
		GiveKey(key, menu_keys.count(key) ? "bxt_presets" : nullptr);
	}

	// The engine only calls this when the keys are for the game. It gets here with an open menu if Key_Event() wasn't
	// found, or if this version of the game is wrong about the console.
	int __cdecl HUD_Key_Event(int down, int key, const char* binding)
	{
		if (!down || !menu.IsOpen())
			return next_HUD_Key_Event(down, key, binding);
		GiveKey(key, binding);
		return 0;
	}

	void __cdecl V_CalcRefdef(ref_params_t* params)
	{
		mouse::Frame(params);
		next_V_CalcRefdef(params);
	}

	void __cdecl HUD_VidInit()
	{
		// A new map or a loaded save, which has its own angles.
		mouse::active = false;
		menu.Close();
		next_HUD_VidInit();
	}

	struct GameCanvas : Canvas
	{
		GameCanvas()
		{
			bxt_screen screen;
			api->screen(plugin, &screen);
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
			if (const auto client = Client())
				client->pfnDrawConsoleStringLen(text.c_str(), &length, &height);
			return length;
		}
	};

	void BXT_CALL Hud(bxt_plugin*, const char*, void*)
	{
		frames_not_drawn = 0;
		if (!menu.IsOpen())
			return;
		GameCanvas canvas;
		menu.Draw(canvas);
	}

	// Whether the game has just started, and not only this plugin.
	bool FirstStart()
	{
		constexpr char NAME[] = "BXT_PRESETS_STARTED";
		#ifdef _WIN32
		const bool first = !GetEnvironmentVariableA(NAME, nullptr, 0);
		SetEnvironmentVariableA(NAME, "1");
		#else
		const bool first = !getenv(NAME);
		setenv(NAME, "1", 1);
		#endif
		return first;
	}

	// The game runs its config files in the first frame, and they would change what the preset has.
	constexpr int FRAMES_BEFORE_RESTORE = 10;
	int frames_to_restore = 0;

	void BXT_CALL Frame(bxt_plugin*, const char*, void*)
	{
		if (frames_to_restore > 0 && --frames_to_restore == 0 && actions.Restores() && loading::step == loading::Step::NONE)
			actions.Restore();
		if (menu.IsOpen() && (++frames_not_drawn > 30 || MenuIsOff()))
			CloseMenu();
		Actions::Result result;
		if (loading::Frame(result)) {
			Print(result.text);
			if (menu.IsOpen())
				menu.Tell(result);
		}
	}

	void BXT_CALL MenuCommand(bxt_plugin*, int, const char* const*, void*)
	{
		if (menu.IsOpen()) {
			CloseMenu();
			return;
		}
		const auto client = Client();
		const auto level = client ? client->pfnGetLevelName() : nullptr;
		if (!level || !*level) {
			Print("Load a map first, the menu is only there in the game.");
			return;
		}
		if (const auto reason = MenuIsOff()) {
			Print(reason);
			return;
		}
		if (ConsoleOpen())
			Print("Close the console to use the menu. To open it with a key: bind F7 bxt_presets");
		frames_not_drawn = 0;
		FindMenuKeys();
		menu.Open();
	}

	// Names can have spaces, with or without quotes.
	std::string JoinName(int argc, const char* const* argv)
	{
		return Join({ argv, argv + argc }, " ");
	}

	void Finish(const Actions::Result& result)
	{
		Print(result.text);
		if (menu.IsOpen())
			menu.Tell(result);
	}

	void BXT_CALL SaveCommand(bxt_plugin*, int argc, const char* const* argv, void*)
	{
		const auto name = JoinName(argc, argv);
		if (!Files::ValidName(name)) {
			Print("Usage: bxt_presets_save <name>\nNames can have up to 32 letters, digits, spaces, - and _.");
			return;
		}
		// A preset that exists keeps the parts that it has.
		const auto found = files->Find(name);
		const auto parts = found.empty() ? 0 : actions.Parts(found);
		Finish(actions.Save(name, parts ? parts : ALL_PARTS));
	}

	void BXT_CALL LoadCommand(bxt_plugin*, int argc, const char* const* argv, void*)
	{
		if (argc > 0) {
			Finish(actions.Load(JoinName(argc, argv)));
			return;
		}
		const auto names = files->Names();
		Print("Usage: bxt_presets_load <name>");
		Print(names.empty() ? "There are no presets yet." : "Presets: " + Join(names, ", "));
	}

	void BXT_CALL UndoCommand(bxt_plugin*, int, const char* const*, void*)
	{
		Finish(actions.Undo());
	}

	void BXT_CALL Unload(bxt_plugin*, const char*, void*)
	{
		CloseMenu();
	}
}

BXT_PLUGIN_EXPORT int BXT_CALL bxt_plugin_main(const bxt_api* bxt, bxt_plugin* self)
{
	api = bxt;
	plugin = self;
	if (api->version < 5) {
		Print("The preset menu needs a newer version of Bunnymod XT, with plugin API 5.");
		return 0;
	}

	files = std::make_unique<Files>(Folder() / "saved");

	const auto cvar = [](bxt_cvar*& out, const char* name, const char* value) {
		out = api->cvar(plugin, name, value);
		return out != nullptr;
	};
	if (!cvar(cvars.plugin_settings, "bxt_presets_plugin_settings", "bxt_* hli_*")
		|| !cvar(cvars.exclude, "bxt_presets_exclude", "_bxt_* bxt_tas_* bxt_taslog*")
		|| !cvar(cvars.mouse_speed, "bxt_presets_mouse_speed", "1")
		|| !cvar(cvars.restore, "bxt_presets_restore", "1")
		|| !api->command(plugin, "bxt_presets", MenuCommand, nullptr)
		|| !api->command(plugin, "bxt_presets_save", SaveCommand, nullptr)
		|| !api->command(plugin, "bxt_presets_load", LoadCommand, nullptr)
		|| !api->command(plugin, "bxt_presets_undo", UndoCommand, nullptr))
		return 0;

	const struct { const char* name; void* detour; void** next; } functions[] = {
		{ "engine:Key_Event", reinterpret_cast<void*>(Key_Event), reinterpret_cast<void**>(&next_Key_Event) },
		{ "client:HUD_Key_Event", reinterpret_cast<void*>(HUD_Key_Event), reinterpret_cast<void**>(&next_HUD_Key_Event) },
		{ "client:V_CalcRefdef", reinterpret_cast<void*>(V_CalcRefdef), reinterpret_cast<void**>(&next_V_CalcRefdef) },
		{ "client:HUD_VidInit", reinterpret_cast<void*>(HUD_VidInit), reinterpret_cast<void**>(&next_HUD_VidInit) },
	};
	for (const auto& function : functions)
		if (!api->hook_bxt(plugin, function.name, function.detour, function.next)) {
			Print(std::string("This version of Bunnymod XT doesn't have ") + function.name + ", which the preset menu needs.");
			return 0;
		}

	api->on(plugin, BXT_EVENT_HUD, Hud, nullptr);
	api->on(plugin, BXT_EVENT_FRAME, Frame, nullptr);
	api->on(plugin, BXT_EVENT_UNLOAD, Unload, nullptr);

	last::names = last::Read();
	if (FirstStart() && !last::names.empty())
		frames_to_restore = FRAMES_BEFORE_RESTORE;
	return 1;
}
