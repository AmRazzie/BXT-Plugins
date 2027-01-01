// The preset menu with a game that isn't there.
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <list>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <bxt_plugin.h>
#include <hlsdk.hpp>
#include "HLSDK/common/cvardef.h"
#include "HLSDK/public/keydefs.h"

#include "binds.hpp"
#include "draw.hpp"
#include "menu.hpp"
#include "presets.hpp"

using namespace presets;
namespace fs = std::filesystem;

BXT_PLUGIN_EXPORT int BXT_CALL bxt_plugin_main(const bxt_api* api, bxt_plugin* plugin);

static int checks = 0;
static int failures = 0;

#define CHECK(condition) \
	do { \
		++checks; \
		if (!(condition)) { \
			++failures; \
			std::cout << "FAILED: " << __FILE__ << ":" << __LINE__ << ": " #condition "\n"; \
		} \
	} while (0)

struct FakeVariable
{
	std::string own_name, value;
	cvar_t cvar = {};
};

static struct
{
	std::string console, drawn;
	std::vector<std::string> queue;
	size_t biggest_frame = 0;
	std::map<std::string, bxt_command_fn> commands;
	std::map<int, bxt_event_fn> events;
	std::map<std::string, void*> detours;
	std::list<FakeVariable> variables;
	cvar_t* first = nullptr;
	std::array<std::string, 256> binds;
	std::array<const char*, 256> bind_pointers = {};
	bool binds_found = true;
	std::vector<int> keys, client_keys;
	bool console_open = false, demo = false;
	std::string level = "maps/c1a0.bsp";
	float angles[3] = { 80, 170, 0 };
	float seen[3] = {};
	int fills = 0;
	cl_enginefunc_t client = {};
	demo_api_t demo_api = {};
	fs::path plugins;
} fake;

void presets::FillRectangle(const Area&, const Color&)
{
	++fake.fills;
}

// Bunnymod XT's names are in its library, which is this program here. The names of plugins are not.
static FakeVariable& AddVariable(const char* name, const std::string& value, bool plugin = false)
{
	fake.variables.emplace_back();
	auto& variable = fake.variables.back();
	variable.own_name = name;
	// Long enough to not be inside of the object.
	variable.own_name.reserve(64);
	variable.value = value;
	variable.cvar.name = plugin ? &variable.own_name[0] : const_cast<char*>(name);
	variable.cvar.string = &variable.value[0];
	variable.cvar.next = fake.first;
	fake.first = &variable.cvar;
	return variable;
}

static FakeVariable* Variable(const std::string& name)
{
	for (auto& variable : fake.variables)
		if (SameName(variable.own_name, name))
			return &variable;
	return nullptr;
}

static std::string Value(const std::string& name)
{
	const auto variable = Variable(name);
	return variable ? variable->value : "<none>";
}

static void SetVariable(const std::string& name, const std::string& value)
{
	const auto variable = Variable(name);
	variable->value = value;
	variable->cvar.string = &variable->value[0];
}

static void SetBind(const std::string& key, const std::string& command)
{
	const int number = KeyNumber(key);
	CHECK(number >= 0);
	fake.binds[number] = command;
	fake.bind_pointers[number] = fake.binds[number].c_str();
}

static std::string GetBind(const std::string& key)
{
	return fake.binds[KeyNumber(key)];
}

static const char* GameLookup(const char* command)
{
	static std::string name;
	// The engine only leaves out the + of its own binds, and finds the first one that starts with the command.
	const auto matches = [&](const std::string& bind) {
		return !bind.empty() && SameName(bind.substr(bind[0] == '+', std::strlen(command)), command);
	};
	for (int key = 0; key < 256; ++key)
		if (fake.bind_pointers[key] && matches(fake.bind_pointers[key])) {
			name = KeyName(key);
			return name.c_str();
		}
	return nullptr;
}

static std::set<std::string> loaded;
static bool plugins_changed = false;

static void SaveLoaded()
{
	std::ofstream file(fake.plugins / "settings.json");
	file << "{\n    \"enabled\": true,\n    \"loaded\": [";
	bool first = true;
	for (const std::string name : { "camera", "tankfird" })
		if (loaded.count(name)) {
			file << (first ? "\n        \"" : ",\n        \"") << name << '"';
			first = false;
		}
	file << "]\n}\n";
}

static void RunLine(const std::string& line)
{
	std::vector<std::string> words;
	std::istringstream stream(line);
	for (std::string word; stream >> std::ws, stream.peek() == '"' ? stream.get(), std::getline(stream, word, '"') : stream >> word;)
		words.push_back(word);
	if (words.empty())
		return;
	if (words[0] == "bind") {
		SetBind(words[1], words.size() > 2 ? words[2] : "");
	} else if (words[0] == "unbind") {
		SetBind(words[1], "");
	} else if (words[0] == "bxt_plugins_load") {
		plugins_changed = true;
		loaded.insert(words[1]);
		SaveLoaded();
		// It gets its variables now, with the values from the last time.
		if (words[1] == "camera" && !Variable("bxt_camera"))
			AddVariable("bxt_camera", "1", true);
	} else if (words[0] == "bxt_plugins_unload") {
		plugins_changed = true;
		loaded.erase(words[1]);
		SaveLoaded();
	} else {
		CHECK(Variable(words[0]) && words.size() == 2);
		if (Variable(words[0]) && words.size() == 2)
			SetVariable(words[0], words[1]);
	}
}

static bxt_api MakeApi()
{
	bxt_api api{};
	api.version = 5;
	api.print = [](bxt_plugin*, const char* text) { fake.console += text; };
	api.run = [](bxt_plugin*, const char* text) { fake.queue.push_back(text); };
	api.on = [](bxt_plugin*, bxt_event event, bxt_event_fn function, void*) { fake.events[event] = function; };
	api.command = [](bxt_plugin*, const char* name, bxt_command_fn function, void*) { fake.commands[name] = function; return 1; };
	api.cvar = [](bxt_plugin*, const char* name, const char* value) { return reinterpret_cast<bxt_cvar*>(&AddVariable(name, value, true)); };
	api.cvar_string = [](bxt_plugin*, bxt_cvar* cvar, char* out, size_t size) {
		const auto& value = reinterpret_cast<FakeVariable*>(cvar)->value;
		if (size)
			std::snprintf(out, size, "%s", value.c_str());
		return value.size();
	};
	api.cvar_float = [](bxt_plugin*, bxt_cvar* cvar) { return std::strtof(reinterpret_cast<FakeVariable*>(cvar)->value.c_str(), nullptr); };
	api.cvar_set = [](bxt_plugin*, bxt_cvar* cvar, const char* value) { reinterpret_cast<FakeVariable*>(cvar)->value = value; };
	api.draw_text = [](bxt_plugin*, int x, int, const char* text, const float*) { fake.drawn += std::string(text) + '\n'; return x; };
	api.screen = [](bxt_plugin*, bxt_screen* out) { *out = { 640, 480, 14 }; };
	api.get_interface = [](bxt_plugin*, const char* name) -> void* {
		if (!std::strcmp(name, "cl_enginefuncs")) return &fake.client;
		if (!std::strcmp(name, "engine:cvar_vars")) return &fake.first;
		return nullptr;
	};
	// The function that finds a bind only has the address of the array between other code.
	api.read_memory = [](bxt_plugin*, const void* address, void* out, size_t size) {
		const auto at = reinterpret_cast<uintptr_t>(address), array = reinterpret_cast<uintptr_t>(fake.bind_pointers.data());
		if (address == reinterpret_cast<const void*>(GameLookup)) {
			std::memset(out, 0x90, size);
			if (fake.binds_found && size > 20)
				std::memcpy(static_cast<char*>(out) + 7, &array, sizeof(array));
			return 1;
		}
		if (at >= array && at + size <= array + sizeof(fake.bind_pointers)) {
			std::memcpy(out, address, size);
			return 1;
		}
		for (const auto& bind : fake.binds)
			if (at >= reinterpret_cast<uintptr_t>(bind.c_str()) && at + size <= reinterpret_cast<uintptr_t>(bind.c_str()) + bind.size() + 1) {
				std::memcpy(out, address, size);
				return 1;
			}
		return 0;
	};
	api.hook_bxt = [](bxt_plugin*, const char* name_, void* detour, void** next) {
		const std::string name(name_);
		fake.detours[name] = detour;
		if (name == "engine:Key_Event")
			*next = reinterpret_cast<void*>(+[](int key, int down) { fake.keys.push_back(down ? key : -key); });
		else if (name == "client:HUD_Key_Event")
			*next = reinterpret_cast<void*>(+[](int, int key, const char*) { fake.client_keys.push_back(key); return 1; });
		else if (name == "client:V_CalcRefdef")
			*next = reinterpret_cast<void*>(+[](ref_params_t* params) { std::copy(params->cl_viewangles + 0, params->cl_viewangles + 3, fake.seen); });
		else if (name == "client:HUD_VidInit")
			*next = reinterpret_cast<void*>(+[] {});
		return 1;
	};
	return api;
}

static void Command(const std::string& name, const std::vector<const char*>& args = {})
{
	fake.commands.at(name)(nullptr, static_cast<int>(args.size()), args.data(), nullptr);
}

static void Frame(float yaw = 0, float pitch = 0)
{
	size_t size = 0;
	const auto queue = std::move(fake.queue);
	fake.queue.clear();
	for (const auto& line : queue) {
		size += line.size() + 1;
		RunLine(line);
	}
	fake.biggest_frame = std::max(fake.biggest_frame, size);

	fake.angles[0] = std::min(std::max(fake.angles[0] + pitch, -89.0f), 89.0f);
	fake.angles[1] = std::remainder(fake.angles[1] + yaw, 360.0f);
	ref_params_t params{};
	std::copy(fake.angles, fake.angles + 3, params.cl_viewangles);
	reinterpret_cast<void (__cdecl*)(ref_params_t*)>(fake.detours["client:V_CalcRefdef"])(&params);
	fake.drawn.clear();
	fake.events[BXT_EVENT_HUD](nullptr, "", nullptr);
	fake.events[BXT_EVENT_FRAME](nullptr, "", nullptr);
}

static void Frames()
{
	for (int i = 0; i < 20; ++i) {
		Frame();
		// The plugin gives Bunnymod XT time for this.
		if (std::exchange(plugins_changed, false))
			std::this_thread::sleep_for(std::chrono::milliseconds(220));
	}
}

static void Key(int key, bool down = true)
{
	reinterpret_cast<void (__cdecl*)(int, int)>(fake.detours["engine:Key_Event"])(key, down);
}

static void Press(int key)
{
	Key(key);
	Key(key, false);
}

static void Type(const std::string& text)
{
	for (const auto letter : text) {
		const bool upper = letter >= 'A' && letter <= 'Z';
		if (upper)
			Key(K_SHIFT);
		Press(upper ? letter - 'A' + 'a' : letter);
		if (upper)
			Key(K_SHIFT, false);
	}
}

static bool Drawn(const std::string& text) { return fake.drawn.find(text) != std::string::npos; }
static bool Printed(const std::string& text) { return fake.console.find(text) != std::string::npos; }

static std::string ReadFile(const fs::path& path)
{
	std::ifstream file(path);
	return std::string(std::istreambuf_iterator<char>(file), {});
}

static void TestFiles()
{
	CHECK(Matches("BXT_hud", "hli_* bxt_*") && !Matches("bxt", "bxt_*") && Matches("a", "b a") && !Matches("ab", "a") && !Matches("a", ""));
	CHECK(Files::ValidName("My run-2_a") && !Files::ValidName("") && !Files::ValidName("../a") && !Files::ValidName("a.b")
		&& !Files::ValidName("NUL") && !Files::ValidName("com1") && !Files::ValidName(" a") && !Files::ValidName(std::string(33, 'a')));

	const fs::path folder = fake.plugins / "test files";
	const Files files(folder);
	CHECK(files.Names().empty());

	Preset preset;
	preset.parts[BXT_SETTINGS] = { { "bxt_hud_color", "255 0 0" }, { "bxt_empty", "" }, { "bxt_bad", "a\"b" } };
	preset.parts[PLUGIN_SETTINGS] = { { "hli_nodes", "1" } };
	preset.parts[PLUGINS] = { { "camera", "1" }, { "tankfird", "0" } };
	preset.parts[BINDS] = { { "w", "+forward" }, { "F7", "say // hi; kill" }, { "MOUSE3", "" } };
	std::vector<std::string> skipped;
	CHECK(files.Write("One", preset, skipped) && skipped == std::vector<std::string>{ "bxt_bad" });
	CHECK(files.Names() == std::vector<std::string>{ "One" } && files.Find("ONE") == "One");
	Preset read;
	std::vector<int> wrong;
	CHECK(files.Read("One", read, wrong) && wrong.empty() && read.Included() == ALL_PARTS);
	preset.parts[BXT_SETTINGS].erase("bxt_bad");
	for (int part = 0; part < PART_COUNT; ++part)
		CHECK(std::equal(preset.parts[part].begin(), preset.parts[part].end(), read.parts[part].begin(), read.parts[part].end()));

	// Edited by hand.
	std::ofstream(folder / "edited.cfg") << "\xEF\xBB\xBF" "bind mouse1 \"+attack\" // shoot\r\nBIND W +forward\r\n\r\nbxt_hud 1\r\n"
		"bxt_hud\nquit now please\nbxt;quit 1\nbxt_plugins_load all\nbind x\nunbind Q\n";
	Preset edited;
	CHECK(files.Read("edited", edited, wrong));
	CHECK(wrong == (std::vector<int>{ 5, 6, 7, 8, 9 }));
	CHECK(edited.parts[BINDS] == (Values{ { "MOUSE1", "+attack" }, { "w", "+forward" }, { "q", "" } }));
	CHECK(edited.parts[BXT_SETTINGS] == (Values{ { "bxt_hud", "1" } }) && edited.Included() == (1u << BXT_SETTINGS | 1u << BINDS));

	CHECK(files.Rename("One", "one") && files.Names()[1] == "one" && files.Delete("one") && !files.Delete("one"));
}

static void TestKeys()
{
	for (int key = 0; key < 256; ++key)
		CHECK(KeyName(key).empty() || KeyNumber(KeyName(key)) == key);
	CHECK(KeyName(K_F1 + 6) == "F7" && KeyName('a') == "a" && KeyName(';') == "SEMICOLON" && KeyNumber("nope") == -1 && KeyNumber("") == -1);
}

static std::string Saved(const std::string& name)
{
	return ReadFile(fake.plugins / "presets" / "saved" / (name + ".cfg"));
}

static void TestPlugin()
{
	auto old = MakeApi();
	old.version = 4;
	CHECK(!bxt_plugin_main(&old, nullptr) && Printed("needs a newer version"));
	fake.console.clear();
	static const auto api = MakeApi();
	CHECK(bxt_plugin_main(&api, nullptr) && fake.detours.size() == 4);

	AddVariable("bxt_hud", "1");
	AddVariable("bxt_hud_color", "");
	AddVariable("bxt_tas_write_log", "0");
	AddVariable("hli_nodes", "0", true);
	AddVariable("sensitivity", "3", true);
	static std::vector<std::string> many;
	for (int i = 0; i < 100; ++i)
		many.push_back("bxt_plugin_with_many_variables_" + std::to_string(i));
	for (const auto& name : many)
		AddVariable(name.c_str(), "0", true);
	SetBind("w", "+forward");
	SetBind("MOUSE1", "+attack");
	SetBind("MOUSE2", "+attack");
	SetBind("ENTER", "+attack2");
	SetBind("F6", "bxt_presets_load nothing");
	SetBind("F7", "bxt_presets");

	// Without the menu, everything goes to the game.
	Frame();
	CHECK(fake.fills == 0 && fake.seen[0] == 80);
	Press('w');
	CHECK(fake.keys == (std::vector<int>{ 'w', -'w' }));

	// The key that opened it was pressed before.
	Key('w');
	Key((K_F1 + 6));
	fake.keys.clear();
	Command("bxt_presets");
	Frame();
	CHECK(Drawn("No presets yet"));
	Key((K_F1 + 6), false);
	Key('w', false);
	CHECK(fake.keys == (std::vector<int>{ -(K_F1 + 6), -'w' }));

	Press('n');
	Type("My Run");
	Frame();
	CHECK(Drawn("My Run_") && Drawn("Key binds"));
	Press(K_ENTER);
	Frame();
	CHECK(Drawn("Saved \"My Run\".") && Drawn("Same as now."));
	CHECK(fake.keys.size() == 2);
	auto text = Saved("My Run");
	CHECK(text.find("// BXT settings\nbxt_hud \"1\"\nbxt_hud_color \"\"\n\n// Plugin settings") != std::string::npos);
	CHECK(text.find("hli_nodes \"0\"") != std::string::npos && text.find("bxt_plugins_load camera\nbxt_plugins_unload tankfird\n") == std::string::npos);
	CHECK(text.find("bxt_plugins_unload camera\nbxt_plugins_load tankfird\n") != std::string::npos);
	CHECK(text.find("bind \"MOUSE2\" \"+attack\"") != std::string::npos);
	CHECK(text.find("tas") == std::string::npos && text.find("sensitivity") == std::string::npos && text.find("bxt_presets_mouse") == std::string::npos);

	// The same name again isn't possible, but another one with only a part of the settings.
	Press('n');
	Type("my run");
	Press(K_ENTER);
	Frame();
	CHECK(Drawn("There's already a preset"));
	Press(K_ESCAPE);
	SetVariable("bxt_hud", "0");
	Press('n');
	Type("hud");
	for (const int key : { K_F2, K_F3, K_F4 })
		Press(key);
	Press(K_ENTER);
	text = Saved("hud");
	CHECK(text.find("bxt_hud \"0\"") != std::string::npos && text.find("bind") == std::string::npos && text.find("plugin_") == std::string::npos);

	// Everything changes, with a plugin that has to be loaded first.
	std::ofstream(fake.plugins / "presets" / "saved" / "all.cfg") << "bxt_hud 1\nbxt_camera 0\nsensitivity 5\nbxt_gone 1\nwhat\n"
		"bxt_plugin_load camera\nbxt_plugin_unload tankfird\nbxt_plugins_load removed\nbind F7 kill\nbind e +use\nunbind w\n";
	fake.console.clear();
	Command("bxt_presets_load", { "ALL" });
	Command("bxt_presets_load", { "hud" });
	CHECK(Printed("still loading"));
	Frames();
	CHECK(Printed("Loaded \"all\". 7 things changed. Line 5 of its file isn't right. 1 setting isn't in the game now, for example bxt_gone."));
	CHECK(Value("bxt_hud") == "1" && Value("bxt_camera") == "0" && Value("sensitivity") == "5");
	CHECK(loaded == std::set<std::string>{ "camera" });
	CHECK(GetBind("F7") == "bxt_presets" && GetBind("e") == "+use" && GetBind("w").empty() && GetBind("MOUSE1") == "+attack");

	// Undo, and again to return.
	Press('z');
	Frames();
	CHECK(Value("bxt_hud") == "0" && Value("sensitivity") == "3" && loaded == std::set<std::string>{ "tankfird" });
	CHECK(GetBind("e").empty() && GetBind("w") == "+forward");
	Command("bxt_presets_undo");
	Frames();
	CHECK(Value("bxt_hud") == "1" && Value("sensitivity") == "5" && GetBind("e") == "+use");
	Command("bxt_presets_undo");
	Frames();

	// Many changes take several frames.
	for (const auto& name : many)
		SetVariable(name, "123");
	fake.biggest_frame = 0;
	Command("bxt_presets_load", { "My", "Run" });
	Frames();
	CHECK(Value(many[0]) == "0" && Value(many[99]) == "0" && fake.biggest_frame > 500 && fake.biggest_frame <= 1024);

	// The key for the menu closes it, and its release doesn't go to the game.
	fake.keys.clear();
	Press((K_F1 + 6));
	Frame();
	CHECK(fake.drawn.empty() && fake.keys.empty());
	Press((K_F1 + 6));
	CHECK(fake.keys.size() == 2);

	// Updating keeps the parts.
	SetVariable("bxt_hud", "2");
	Command("bxt_presets_save", { "hud" });
	CHECK(Saved("hud").find("bxt_hud \"2\"") != std::string::npos && Saved("hud").find("bind") == std::string::npos);
	Command("bxt_presets_save", { "a/b" });
	CHECK(Printed("Usage: bxt_presets_save"));

	// A version of the game where the binds can't be found.
	SetBind("F6", "");
	fake.binds_found = false;
	fake.console.clear();
	Command("bxt_presets_save", { "no binds" });
	CHECK(Printed("Key binds couldn't be read") && Saved("no binds").find("bind \"") == std::string::npos);
	Command("bxt_presets_load", { "all" });
	Frames();
	CHECK(GetBind("F7") == "bxt_presets" && GetBind("e") == "+use" && Printed("Undo won't bring back your key binds"));
	Command("bxt_presets_undo");
	Frames();
	CHECK(GetBind("e") == "+use" && GetBind("MOUSE1") == "+attack");
	fake.binds_found = true;
}

static void TestInput()
{
	fake.console.clear();
	fake.keys.clear();
	fake.client_keys.clear();
	std::copy_n(std::array<float, 3>{ 80, 170, 0 }.data(), 3, fake.angles);

	// The picture stays, even when looking down, and the pointer clicks on Close.
	Command("bxt_presets");
	Frame();
	CHECK(fake.seen[0] == 80 && fake.seen[1] == 170 && fake.angles[0] == 60);
	const auto button_at = [](float y) {
		// 3 * 0.022 degrees for one step of the mouse. From the middle, across the 180 degrees.
		for (int i = 0; i < 40; ++i)
			Frame(-0.066f * 5);
		Frame(0, 0.066f * y);
		CHECK(fake.seen[0] == 80 && fake.seen[1] == 170);
	};
	button_at(-200);
	// Goes down until something is there.
	for (int i = 0; i < 60; ++i) {
		Frame(0, 0.066f * 5);
		Press(K_MOUSE1);
		Frame();
		if (Drawn("Name of the new preset:"))
			break;
	}
	CHECK(Drawn("Name of the new preset:"));
	Press(K_ESCAPE);
	Press(K_ESCAPE);
	Frame();
	CHECK(fake.drawn.empty() && fake.angles[0] == 80 && fake.angles[1] == 170 && fake.keys.empty());
	// Loading "hud" or another one with the first click is fine, but it has to be finished.
	Frames();

	// A teleporter turns the player.
	Command("bxt_presets");
	Frame();
	Frame(100);
	Frame();
	CHECK(std::abs(fake.seen[1] + 90) < 0.01f);
	Command("bxt_presets");
	CHECK(std::abs(fake.angles[1] + 90) < 0.01f);

	// The console gets its keys.
	fake.console_open = true;
	fake.console.clear();
	Command("bxt_presets");
	CHECK(Printed("Close the console"));
	Press('n');
	CHECK(fake.keys.size() == 2);
	// Also if the game only seems to have an open console.
	const auto client_key = reinterpret_cast<int (__cdecl*)(int, int, const char*)>(fake.detours["client:HUD_Key_Event"]);
	CHECK(client_key(1, 'n', "") == 0 && fake.client_keys.empty());
	Frame();
	CHECK(Drawn("Name of the new preset:"));
	fake.console_open = false;
	Press(K_ESCAPE);
	fake.keys.clear();
	Press('`');
	CHECK(fake.keys.size() == 2 && client_key(1, 'n', "") == 1);

	// Demos turn the view.
	fake.demo = true;
	Command("bxt_presets");
	Frame(30);
	Frame();
	CHECK(std::abs(fake.angles[1] + 60) < 0.01f && Drawn("BXT presets"));
	Press(K_ESCAPE);
	CHECK(std::abs(fake.angles[1] + 60) < 0.01f);
	fake.demo = false;

	// Without a HUD or after loading a save, the game gets its keys back.
	Command("bxt_presets");
	for (int i = 0; i < 40; ++i)
		fake.events[BXT_EVENT_FRAME](nullptr, "", nullptr);
	Frame();
	CHECK(fake.drawn.empty());
	Command("bxt_presets");
	reinterpret_cast<void (__cdecl*)()>(fake.detours["client:HUD_VidInit"])();
	Frame();
	CHECK(fake.drawn.empty());
	fake.level = "";
	Command("bxt_presets");
	CHECK(Printed("Load a map first"));
	fake.level = "maps/c1a0.bsp";

	// Rename and delete.
	Command("bxt_presets");
	Press(K_HOME);
	Press('r');
	for (int i = 0; i < 3; ++i)
		Press(K_BACKSPACE);
	Type("zz");
	Press(K_ENTER);
	Frame();
	CHECK(Drawn("Renamed \"all\" to \"zz\"."));
	Press(K_DEL);
	Press(K_ESCAPE);
	CHECK(!Saved("zz").empty());
	Press(K_DEL);
	Press(K_ENTER);
	Frame();
	CHECK(Saved("zz").empty() && Drawn("Deleted \"zz\"."));
	for (int i = 0; i < 40; ++i)
		Press(K_MWHEELDOWN);
	fake.events[BXT_EVENT_UNLOAD](nullptr, "", nullptr);
	Frame();
	CHECK(fake.drawn.empty());
}

static void TestRestore(const bxt_api& api)
{
	const auto file = fake.plugins / "presets" / "last.txt";
	const auto saved = fake.plugins / "presets" / "saved";
	std::ofstream(saved / "run.cfg") << "bxt_hud 7\nbind e +use\n";
	std::ofstream(saved / "keys.cfg") << "bind e kill\n";
	// One with everything stays loaded after one with only some parts, until it's deleted.
	CHECK(ReadFile(file).find("My Run\n") != std::string::npos);
	Command("bxt_presets");
	for (const auto& name : { "hud", "My Run" }) {
		Press(K_HOME);
		for (int i = 0; i < 20; ++i) {
			Press(K_DEL);
			Frame();
			if (Drawn(std::string("Delete \"") + name)) {
				Press(K_ENTER);
				break;
			}
			Press(K_ESCAPE);
			Press(K_DOWNARROW);
		}
	}
	Command("bxt_presets");
	CHECK(ReadFile(file).empty());
	Command("bxt_presets_load", { "run" });
	CHECK(ReadFile(file).empty()); // Only after it worked.
	Frames();
	CHECK(ReadFile(file) == "run\n");
	Command("bxt_presets_load", { "keys" });
	Frames();
	CHECK(ReadFile(file) == "run\nkeys\n");
	Command("bxt_presets_undo");
	Frames();
	CHECK(ReadFile(file) == "run\n");
	Command("bxt_presets_undo");
	Frames();
	CHECK(ReadFile(file) == "run\nkeys\n");
	Command("bxt_presets");
	Frame();
	CHECK(Drawn("loaded\nrun\n") && Drawn("Load at start: on"));
	Command("bxt_presets");

	const auto change = [] {
		SetVariable("bxt_hud", "1");
		SetBind("e", "");
		fake.console.clear();
	};
	const auto start = [&](bool game) {
		fake.events[BXT_EVENT_UNLOAD](nullptr, "", nullptr);
		if (game) {
			#ifdef _WIN32
			SetEnvironmentVariableA("BXT_PRESETS_STARTED", nullptr);
			#else
			unsetenv("BXT_PRESETS_STARTED");
			#endif
		}
		CHECK(bxt_plugin_main(&api, nullptr));
	};
	// Only the plugin starts again.
	change();
	start(false);
	Frames();
	CHECK(Value("bxt_hud") == "1");
	// The config files come first.
	start(true);
	Frame();
	CHECK(Value("bxt_hud") == "1");
	Frames();
	CHECK(Value("bxt_hud") == "7" && GetBind("e") == "kill" && Printed("Restored \"run\" and \"keys\" from the last time. 2 things changed."));
	CHECK(ReadFile(file) == "run\nkeys\n");

	// It's turned off.
	Command("bxt_presets");
	Press('s');
	Frame();
	CHECK(Drawn("Load at start: off"));
	change();
	const auto main_with_off = [&] {
		start(true);
		for (auto& variable : fake.variables)
			if (variable.own_name == "bxt_presets_restore")
				variable.value = "0";
	};
	main_with_off();
	Frames();
	CHECK(Value("bxt_hud") == "1" && ReadFile(file) == "run\nkeys\n");

	// One was renamed in the menu, and one was deleted outside of the game.
	Command("bxt_presets");
	Press(K_END);
	Press('r');
	Type("2");
	Press(K_ENTER);
	Command("bxt_presets");
	CHECK(ReadFile(file) == "run2\nkeys\n");
	fs::remove(saved / "keys.cfg");
	change();
	start(true);
	Frames();
	CHECK(Value("bxt_hud") == "7" && Printed("The preset \"keys\" from the last time isn't there anymore.") && ReadFile(file) == "run2\n");
}

// The player hides the plugin or turns off the keybinds of all plugins, with the commands of Bunnymod XT.
static void TestToggles()
{
	static bool hidden, keys_off;
	static auto api = MakeApi();
	api.version = 9;
	api.hud_hidden = [](bxt_plugin*) { return static_cast<int>(hidden); };
	api.keys_off = [](bxt_plugin*) { return static_cast<int>(keys_off); };
	CHECK(bxt_plugin_main(&api, nullptr));
	const auto open = [] {
		fake.drawn.clear();
		Frame();
		return !fake.drawn.empty();
	};
	for (const auto off : { &hidden, &keys_off }) {
		CHECK(!open());
		Command("bxt_presets");
		CHECK(open());
		*off = true;
		Frame();
		CHECK(!open());
		fake.console.clear();
		Command("bxt_presets");
		CHECK(!open() && Printed(off == &hidden ? "bxt_plugins_hud presets 1" : "bxt_plugins_keys 1"));
		*off = false;
		CHECK(!open());
	}
}

int main(int, char** argv)
{
	// The folder of this program is the folder of the plugin.
	const auto own = fs::absolute(argv[0]).parent_path();
	fake.plugins = own.parent_path();
	if (own.filename() != "presets") {
		std::cout << "Has to be in a folder called presets\n";
		return 1;
	}
	fs::remove_all(own / "saved");
	fs::remove(own / "last.txt");
	fs::remove_all(fake.plugins / "test files");
	for (const auto name : { "camera", "tankfird", "not a plugin" })
		fs::create_directories(fake.plugins / name);
	std::ofstream(fake.plugins / "camera" / "main.lua");
	std::ofstream(fake.plugins / "tankfird" / "main.lua");
	loaded = { "tankfird" };
	SaveLoaded();

	fake.client.pfnGetLevelName = []() -> const char* { return fake.level.c_str(); };
	fake.client.Key_LookupBinding = GameLookup;
	fake.client.Con_IsVisible = [] { return static_cast<int>(fake.console_open); };
	fake.client.pfnGetCvarPointer = [](const char* name) -> cvar_s* { const auto variable = Variable(name); return variable ? &variable->cvar : nullptr; };
	fake.client.pfnGetCvarFloat = [](char* name) { return std::string(name) == "sensitivity" ? 3.0f : 0.022f; };
	fake.client.pfnDrawConsoleStringLen = [](const char* text, int* length, int* height) { *length = static_cast<int>(std::strlen(text)) * 7; *height = 14; };
	fake.client.GetViewAngles = [](float* out) { std::copy(fake.angles, fake.angles + 3, out); };
	fake.client.SetViewAngles = [](float* in) { std::copy(in, in + 3, fake.angles); };
	fake.demo_api.IsPlayingback = [] { return static_cast<int>(fake.demo); };
	fake.client.pDemoAPI = &fake.demo_api;

	TestFiles();
	TestKeys();
	TestPlugin();
	TestInput();
	static const auto api = MakeApi();
	TestRestore(api);
	TestToggles();
	std::cout << checks - failures << " of " << checks << " checks passed\n";
	return failures != 0;
}
