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
	std::list<FakeVariable> variables;
	cvar_t* first = nullptr;
	std::array<std::string, 256> binds;
	std::array<const char*, 256> bind_pointers = {};
	bool binds_found = true;
	std::vector<int> keys; // What the game got.
	bool console_open = false;
	std::string level = "maps/c1a0.bsp";
	// The pointer of Bunnymod XT.
	bool pointer = false, mouse_works = true, hidden = false, keys_off = false, down = false, kept = false;
	float x = 0, y = 0;
	int shows = 0, fills = 0;
	bool menu_open = false;
	float top = 30; // Of the bar for switching menus.
	// Where each text was drawn last.
	std::map<std::string, std::array<float, 4>> places;
	cl_enginefunc_t client = {};
	fs::path plugins;
} fake;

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
	api.version = 12;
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
	api.hud_hidden = [](bxt_plugin*) { return static_cast<int>(fake.hidden); };
	api.keys_off = [](bxt_plugin*) { return static_cast<int>(fake.keys_off); };
	api.menu_open = [](bxt_plugin*, int open) {
		fake.menu_open = open != 0;
		return 1;
	};
	api.mouse_show = [](bxt_plugin*, float speed) {
		CHECK(speed == 0); // The one of all menus.
		CHECK(fake.menu_open); // The plugin has to tell first.
		if (!fake.mouse_works || fake.hidden || fake.keys_off)
			return 0;
		++fake.shows;
		fake.pointer = true;
		return 1;
	};
	api.mouse_hide = [](bxt_plugin*) { fake.pointer = false; };
	api.key_down = [](bxt_plugin*) { return static_cast<int>(fake.down); };
	api.keep_key = [](bxt_plugin*) { fake.kept = true; };
	api.menu_look = [](bxt_plugin*, bxt_menu_look* out, size_t) {
		*out = {};
		out->width = 1280;
		out->height = 720;
		out->text_size = 13;
		out->row_height = 26;
		out->top = fake.top;
	};
	api.menu_mouse = [](bxt_plugin*, float* x, float* y) {
		if (!fake.pointer)
			return 0;
		*x = fake.x;
		*y = fake.y;
		return 1;
	};
	api.menu_begin = [](bxt_plugin*) { return static_cast<int>(!fake.hidden); };
	api.menu_end = [](bxt_plugin*) {};
	api.menu_fill = [](bxt_plugin*, float, float, float, float, const float*, float) { ++fake.fills; };
	api.menu_border = [](bxt_plugin*, float, float, float, float, const float*, float) {};
	api.menu_text = [](bxt_plugin*, float x, float y, float width, float height, const char* text, const float*, bxt_font, bxt_align) {
		fake.drawn += std::string(text) + '\n';
		fake.places[text] = { x, y, width, height };
	};
	api.menu_text_width = [](bxt_plugin*, const char* text, bxt_font) { return std::strlen(text) * 7.0f; };
	api.menu_icon = [](bxt_plugin*, float, float, float, float, bxt_icon, const float*) {};
	api.menu_clip = [](bxt_plugin*, float, float, float, float) {};
	api.menu_unclip = [](bxt_plugin*) {};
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
	return api;
}

static void Command(const std::string& name, const std::vector<const char*>& args = {})
{
	fake.commands.at(name)(nullptr, static_cast<int>(args.size()), args.data(), nullptr);
}

static void Frame()
{
	size_t size = 0;
	const auto queue = std::move(fake.queue);
	fake.queue.clear();
	for (const auto& line : queue) {
		size += line.size() + 1;
		RunLine(line);
	}
	fake.biggest_frame = std::max(fake.biggest_frame, size);

	fake.drawn.clear();
	fake.places.clear();
	fake.events[BXT_EVENT_HUD](nullptr, "", nullptr);
	fake.events[BXT_EVENT_FRAME](nullptr, "", nullptr);
}

static void Press(int key);

static void Frames()
{
	for (int i = 0; i < 20; ++i) {
		Frame();
		// The plugin gives Bunnymod XT time for this.
		if (std::exchange(plugins_changed, false))
			std::this_thread::sleep_for(std::chrono::milliseconds(220));
	}
}

// Like Bunnymod XT: the plugin with the pointer hears about keys, and the game gets the ones that it doesn't keep.
static void Key(int key, bool down = true)
{
	fake.kept = false;
	if (fake.pointer && !fake.console_open) {
		auto name = KeyName(key);
		if (key == K_SHIFT)
			name = "shift";
		for (auto& letter : name)
			letter = static_cast<char>(std::tolower(static_cast<unsigned char>(letter)));
		fake.down = down;
		fake.events[BXT_EVENT_KEY](nullptr, name.c_str(), nullptr);
	}
	const bool mouse = key == K_MOUSE1 || key == K_MWHEELUP || key == K_MWHEELDOWN || key == K_ESCAPE;
	if (fake.kept || (mouse && fake.pointer))
		return;
	fake.keys.push_back(down ? key : -key);
	// The game runs what the key is bound to.
	if (down && !fake.console_open && fake.binds[key] == "bxt_presets")
		fake.commands.at("bxt_presets")(nullptr, 0, nullptr, nullptr);
}

// Moves the pointer to a text in the menu and clicks it.
static void ClickOn(const std::string& text)
{
	Frame();
	CHECK(fake.places.count(text) == 1);
	const auto place = fake.places[text];
	fake.x = place[0] + std::min(place[2], 20.0f) / 2;
	fake.y = place[1] + place[3] / 2;
	Press(K_MOUSE1);
	Frame();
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
	old.version = 11;
	CHECK(!bxt_plugin_main(&old, nullptr) && Printed("needs a newer version"));
	fake.console.clear();
	static const auto api = MakeApi();
	CHECK(bxt_plugin_main(&api, nullptr));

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
	CHECK(fake.fills == 0);
	Press('w');
	CHECK(fake.keys == (std::vector<int>{ 'w', -'w' }));

	fake.keys.clear();
	Command("bxt_presets");
	Frame();
	CHECK(fake.pointer && Drawn("No presets yet"));
	// The player can still walk and shoot in the game's other keys, but the menu keeps its own.
	Press('x');
	CHECK(fake.keys == (std::vector<int>{ 'x', -'x' }));
	fake.keys.clear();

	Press('n');
	Type("My Run");
	Frame();
	CHECK(Drawn("My Run\n") && Drawn("Key binds"));
	Press(K_ENTER);
	Frame();
	CHECK(Drawn("Saved \"My Run\".") && Drawn("Same as now."));
	// Only the releases reach the game.
	for (const int key : fake.keys)
		CHECK(key < 0);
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
	CHECK(fake.drawn.empty() && !fake.pointer);
	Press((K_F1 + 6));
	Frame();
	CHECK(fake.pointer && Drawn("Presets"));
	Press((K_F1 + 6));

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

	// Clicking, and what would change.
	SetVariable("bxt_hud", "5");
	Command("bxt_presets");
	ClickOn("hud");
	CHECK(Drawn("1 different from now.") && Drawn("bxt_hud\n5 -> 2"));
	ClickOn("Delete");
	CHECK(Drawn("Delete hud? This can't be undone."));
	ClickOn("Cancel");
	CHECK(Drawn("Differences") && !Saved("hud").empty());
	ClickOn("Load");
	Frames();
	CHECK(Value("bxt_hud") == "2" && Drawn("Same as now."));
	ClickOn("Save as new");
	CHECK(Drawn("Name of the new preset:"));
	Press(K_ESCAPE);
	Frame();
	CHECK(fake.pointer && !Drawn("Name of the new preset:"));

	// A key that walks is left to the game, and isn't written on its button.
	SetBind("s", "+back");
	Command("bxt_presets");
	Command("bxt_presets");
	Frame();
	CHECK(Drawn("Load at start\n") && !Drawn("Load at start (S)"));
	fake.keys.clear();
	const auto restore = Value("bxt_presets_restore");
	Press('s');
	CHECK(fake.keys == (std::vector<int>{ 's', -'s' }) && Value("bxt_presets_restore") == restore);
	SetBind("s", "");

	// The menu is moved by its title, and stays there.
	Frame();
	const auto title = fake.places["Presets"];
	fake.x = title[0] + 5;
	fake.y = title[1] + 5;
	Key(K_MOUSE1);
	fake.x += 200;
	Frame();
	Key(K_MOUSE1, false);
	Frame();
	CHECK(fake.places["Presets"][0] > title[0] + 150);
	// Dragged all the way up, it stays below the bar.
	const auto moved = fake.places["Presets"];
	fake.x = moved[0] + 5;
	fake.y = moved[1] + 5;
	Key(K_MOUSE1);
	fake.y = 0;
	Frame();
	Key(K_MOUSE1, false);
	Frame();
	CHECK(fake.places["Presets"][1] == fake.top);
	Press(K_ESCAPE);
	CHECK(!fake.pointer && !fake.menu_open && fs::exists(fake.plugins / "presets" / "window.txt"));

	// Another menu takes the pointer.
	Command("bxt_presets");
	fake.pointer = false;
	const int shows = fake.shows;
	Frame();
	CHECK(fake.shows == shows); // It isn't taken back.
	fake.events[BXT_EVENT_MOUSE_LOST](nullptr, "", nullptr);
	Frame();
	CHECK(fake.drawn.empty() && !fake.menu_open);

	fake.level = "";
	Command("bxt_presets");
	CHECK(Printed("Load a map first") && !fake.pointer);
	fake.level = "maps/c1a0.bsp";
	fake.mouse_works = false;
	Command("bxt_presets");
	CHECK(Printed("the mouse can't be read") && !fake.menu_open);
	fake.mouse_works = true;

	// The console gets its keys.
	fake.console_open = true;
	Command("bxt_presets");
	CHECK(Printed("Close the console"));
	fake.console_open = false;
	Command("bxt_presets");
	Frames();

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
	CHECK(fake.drawn.empty() && !fake.pointer);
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
			if (Drawn(std::string("Delete ") + name + "?")) {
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
	CHECK(Drawn("run\n") && Drawn("Load at start (S)") && Value("bxt_presets_restore") == "1");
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
	// The plugin has a new variable after each start, and the last one is its own.
	std::string off;
	for (auto& variable : fake.variables)
		if (variable.own_name == "bxt_presets_restore")
			off = variable.value;
	CHECK(off == "0");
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
	static const auto api = MakeApi();
	CHECK(bxt_plugin_main(&api, nullptr));
	for (const auto off : { &fake.hidden, &fake.keys_off }) {
		*off = true;
		fake.console.clear();
		Command("bxt_presets");
		Frame();
		CHECK(!fake.pointer && fake.drawn.empty() && Printed(off == &fake.hidden ? "bxt_plugins_hud presets 1" : "bxt_plugins_keys 1"));
		*off = false;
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
	fs::remove(own / "window.txt");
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
