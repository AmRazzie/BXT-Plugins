#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include <hlsdk.hpp>

#include <bxt_plugin.h>

#include "crash.hpp"
#include "explain.hpp"
#include "log.hpp"
#include "plugins.hpp"
#include "times.hpp"

using namespace debugger;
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

static bool Has(const std::string& text, const std::string& part)
{
	return text.find(part) != std::string::npos;
}

static void Write(const fs::path& file, const std::string& contents)
{
	fs::create_directories(file.parent_path());
	std::ofstream(file, std::ios::binary) << contents;
}

// A game with a console, a command queue and Bunnymod XT's functions for plugins.
namespace game
{
	static std::string console, queue;
	static std::map<std::string, std::pair<bxt_command_fn, void*>> commands;
	static std::map<int, std::vector<std::pair<bxt_event_fn, void*>>> events;
	static std::map<std::string, std::string> cvars;
	static const char* printing = nullptr;
	static std::vector<std::pair<std::string, bxt_plugin_times>> times;
	static bool measuring = false;
	static std::vector<std::string> drawn;
	static std::function<void()> print_list, print_info;
	static bool has_console = true;

	typedef void (__cdecl* TextFunction)(const char*);
	typedef int (__cdecl* DemoFunction)();
	static void __cdecl ConsoleEnd(const char* text) { console += text; }
	static void __cdecl QueueEnd(const char* text) { queue += text; }
	static std::string demo_command;
	static TextFunction print = ConsoleEnd, add_text = QueueEnd;
	static int __cdecl DemoEnd() { add_text(demo_command.c_str()); return 1; }
	static DemoFunction read_demo = DemoEnd;

	static void BXT_CALL Print(bxt_plugin*, const char* text) { print(text); }
	static void BXT_CALL Run(bxt_plugin*, const char* text) { queue += std::string(text) + '\n'; }
	static void BXT_CALL On(bxt_plugin*, bxt_event event, bxt_event_fn function, void* user) { events[event].emplace_back(function, user); }
	static int BXT_CALL Command(bxt_plugin*, const char* name, bxt_command_fn function, void* user)
	{
		commands[name] = { function, user };
		return 1;
	}
	static bxt_cvar* BXT_CALL CVar(bxt_plugin*, const char* name, const char* value)
	{
		cvars[name] = value;
		return reinterpret_cast<bxt_cvar*>(&cvars[name]);
	}
	static float BXT_CALL CVarFloat(bxt_plugin*, bxt_cvar* cvar) { return static_cast<float>(std::atof(reinterpret_cast<std::string*>(cvar)->c_str())); }
	static void BXT_CALL Screen(bxt_plugin*, bxt_screen* out) { *out = { 640, 480, 10 }; }
	static int BXT_CALL DrawText(bxt_plugin*, int x, int, const char* text, const float*) { drawn.push_back(text); return x; }
	static void BXT_CALL Measure(bxt_plugin*, int on) { measuring = on != 0; }
	static const char* BXT_CALL PluginTimes(bxt_plugin*, int index, bxt_plugin_times* out)
	{
		if (index < 0 || static_cast<size_t>(index) >= times.size())
			return nullptr;
		*out = times[index].second;
		return times[index].first.c_str();
	}
	static const char* BXT_CALL Printing(bxt_plugin*) { return printing; }
	static void* BXT_CALL Interface(bxt_plugin*, const char*) { return nullptr; }
	static void* BXT_CALL Module(bxt_plugin*, const char*, size_t*) { return nullptr; }
	static int BXT_CALL Build(bxt_plugin*) { return 6153; }
	static int BXT_CALL HookBXT(bxt_plugin*, const char* name, void* detour, void** next)
	{
		const auto hook = [&](auto& function) {
			*next = reinterpret_cast<void*>(function);
			function = reinterpret_cast<std::decay_t<decltype(function)>>(detour);
			return 1;
		};
		if (!std::strcmp(name, "engine:VGuiWrap2_ConPrintf"))
			return hook(print);
		if (!std::strcmp(name, "engine:CL_ReadDemoMessage_OLD"))
			return hook(read_demo);
		if (!std::strcmp(name, "engine:Cbuf_AddText"))
			return hook(add_text);
		return 0;
	}
	static void* BXT_CALL GameFunction(bxt_plugin*, const char*) { return has_console ? reinterpret_cast<void*>(&ConsoleEnd) : nullptr; }

	static void Send(bxt_event event, const char* text = "")
	{
		for (const auto& handler : events[event])
			handler.first(nullptr, text, handler.second);
	}

	// Runs the commands in the queue, like the engine does.
	static void Execute()
	{
		auto now = std::move(queue);
		queue.clear();
		std::replace(now.begin(), now.end(), ';', '\n');
		std::istringstream in(now);
		for (std::string line; std::getline(in, line);) {
			const auto space = line.find(' ');
			const auto name = line.substr(0, space);
			const auto argument = space == std::string::npos ? "" : line.substr(space + 1);
			const char* const argv[] = { argument.c_str() };
			if (name == NEW_COMMANDS + std::string("list") || name == OLD_COMMANDS + std::string("list"))
				print_list();
			else if (name == "bxt_plugins_info" && print_info)
				print_info();
			else if (commands.count(name))
				commands[name].first(nullptr, !argument.empty(), argv, commands[name].second);
		}
	}

	static void Frame()
	{
		Send(BXT_EVENT_FRAME);
		Execute();
	}

	static std::string Typed(const std::string& command)
	{
		console.clear();
		queue += command + '\n';
		Execute(); // The command, and then what it has put into the queue.
		Execute();
		Frame();
		return console;
	}

	static void Start()
	{
		static bxt_api api = {};
		api.version = 6;
		api.screen = Screen;
		api.draw_text = DrawText;
		api.measure = Measure;
		api.plugin_times = PluginTimes;
		api.printing_plugin = Printing;
		api.print = Print;
		api.run = Run;
		api.on = On;
		api.command = Command;
		api.cvar = CVar;
		api.cvar_float = CVarFloat;
		api.get_interface = Interface;
		api.module = Module;
		api.build_number = Build;
		api.hook_bxt = HookBXT;
		api.game_function = GameFunction;

		commands.clear();
		events.clear();
		console.clear();
		queue.clear();
		print = ConsoleEnd;
		add_text = QueueEnd;
		read_demo = DemoEnd;
		if (!print_list)
			print_list = [] { print("Plugins are on. Folder: x\n"); };
		CHECK(bxt_plugin_main(&api, nullptr) == 1);
	}
}

static std::string Explained(const std::string& line, const PluginFolder& folder)
{
	const auto explanation = Explain(line, folder);
	return explanation ? explanation->Text() : "";
}

static void TestScripts(const fs::path& path)
{
	const PluginFolder folder(path);
	Write(path / "script/main.lua", "local x\n\n\tlocal y = bxt.player_entity().origin \r\nbxt.on(\"hud\", function() bxt.playr() end)\n");
	Write(path / "script/plugin.json", "{ \"version\": \"1.0\", \"author\": \"Somebody\" }");

	const std::string start = "Plugin script was turned off because of an error: ";
	auto text = Explained(start + "main.lua:3: attempt to index nil with 'origin'", folder);
	CHECK(Has(text, "The plugin \"script\" had an error, so it was turned off."));
	CHECK(Has(text, "main.lua, line 3: local y = bxt.player_entity().origin\n"));
	CHECK(Has(text, "wants \"origin\" from a value that is nil"));
	CHECK(Has(text, "Somebody"));
	CHECK(Has(Explained(start + "main.lua:4: attempt to call a nil value", folder), "calls bxt.playr, which"));

	// All of these are real messages of Luau and of the plugin system.
	const std::pair<const char*, const char*> errors[] = {
		{ "attempt to call missing method 'foo' of table", "calls \"foo\" on a table" },
		{ "attempt to perform arithmetic (add) on nil and number", "calculates with nil and number" },
		{ "attempt to concatenate string with nil", "nothing to join" },
		{ "attempt to compare nil < number", "can't be compared: nil < number" },
		{ "attempt to get length of a nil value", "expects a list, but the value is a nil" },
		{ "attempt to iterate over a nil value", "expects a list" },
		{ "attempt to index number with 'x'", "wants \"x\" from a number" },
		{ "attempt to modify a readonly table", "isn't allowed" },
		{ "invalid argument #1 to 'floor' (number expected, got string)", "\"floor\" a wrong value. The problem is value number 1: number expected, got string" },
		{ "missing argument #2 to 'rep' (string expected)", "too few values. The problem is value number 2" },
		{ "missing argument #1", "a function too few values. The problem is value number 1." },
		{ "invalid 'for' limit (number expected, got nil)", "isn't a number: number expected, got nil" },
		{ "Expected identifier when parsing expression, got '='", "syntax error" },
		{ "Expected 'end' (to close 'then' at column 9), got <eof>", "missing for the \"then\" at column 9" },
		{ "Expected ')' (to close '(' at line 2), got 'end'", "the \"(\" in line 2 is never closed" },
		{ "Expected <eof>, got 'end'", "one \"end\" too many" },
		{ "Malformed string; did you forget to finish it?", "starts with a quote" },
		{ "Incomplete statement: expected assignment or a function call", "syntax error" },
		{ "stack overflow", "calls itself" },
		{ "it ran for longer than 250 ms", "took too long" },
		{ "this can only be used in the \"hud\" event", "outside of the \"hud\" event" },
		{ "entities don't have a field called foo", "wants \"foo\" from an entity" },
		{ "couldn't add the command sv_cheats, the game or Bunnymod XT already uses this name", "wants to add sv_cheats," },
		{ "Please install my other plugin", "stopped with this message: Please install my other plugin" },
	};
	for (const auto& error : errors) {
		text = Explained(start + "main.lua:1: " + error.first, folder);
		CHECK(Has(text, error.second));
		if (!Has(text, error.second))
			std::cout << error.first << " => " << text;
	}
	CHECK(Has(Explained(start + "not enough memory", folder), "64 MB"));
	CHECK(Has(Explained(start + "couldn't read util/none.lua", folder), "needs the file util/none.lua"));
	CHECK(Has(Explained(start + "something new", folder), "The plugin system says: something new"));
}

// A small DLL file with one import, and maybe the function of a plugin.
static std::string MakeLibrary(bool is_32_bit, bool has_main, const std::string& import)
{
	std::string file(0x600, '\0');
	const auto put = [&](size_t offset, uint32_t value, size_t size = 4) { std::memcpy(&file[offset], &value, size); };
	const auto text = [&](size_t offset, const std::string& value) { value.copy(&file[offset], value.size()); };
	text(0, "MZ");
	put(0x3C, 0x80);
	text(0x80, "PE");
	put(0x84, is_32_bit ? 0x14C : 0x8664, 2);
	put(0x86, 1, 2); // Sections.
	put(0x94, 0xE0, 2); // Size of the optional header, which starts at 0x98.
	put(0x98 + 96, 0x1000); // Exports.
	put(0x98 + 104, 0x1100); // Imports.
	const size_t section = 0x98 + 0xE0;
	put(section + 12, 0x1000);
	put(section + 16, 0x400);
	put(section + 20, 0x200);
	put(0x200 + 24, 1);
	put(0x200 + 32, 0x1040);
	put(0x240, 0x1050);
	text(0x250, has_main ? "bxt_plugin_main" : "something_else");
	put(0x300 + 12, 0x1180);
	text(0x380, import);
	return file;
}

static void TestLibraries(const fs::path& path)
{
	const PluginFolder folder(path);
	Write(path / "good/plugin.dll", MakeLibrary(true, true, "does-not-exist.dll"));
	Write(path / "wide/plugin.dll", MakeLibrary(false, true, "a.dll"));
	Write(path / "broken/plugin.dll", MakeLibrary(true, false, "a.dll").substr(0, 0x130));
	Write(path / "text/plugin.dll", "<html>Not found</html>");
	Write(path / "debug/plugin.dll", MakeLibrary(true, true, "VCRUNTIME999D.dll"));

	const auto good = folder.PluginLibrary("good");
	CHECK(good.readable && good.is_32_bit && good.has_main);
	CHECK(good.needs == std::vector<std::string>{ "does-not-exist.dll" });
	CHECK(!ReadLibrary(path / "none.dll").readable);
	const auto broken = folder.PluginLibrary("broken"); // Doesn't read outside of the file.
	CHECK(broken.readable && !broken.has_main && broken.needs.empty());

	const auto explain = [&](const std::string& plugin, const std::string& error) { return ExplainPluginError(plugin, error, folder).Text(); };
	CHECK(Has(explain("wide", "plugin.dll isn't a 32-bit library"), "built for 64-bit programs"));
	CHECK(Has(explain("text", "plugin.dll isn't a 32-bit library"), "damaged or isn't a DLL"));
	CHECK(Has(explain("good", "it doesn't export bxt_plugin_main"), "BXT_PLUGIN_EXPORT"));
	CHECK(Has(explain("good", "it refused to load"), "itself decided"));
	CHECK(Has(explain("good", "couldn't load plugin.dll, Windows error 1114"), "failed while it was starting"));
	CHECK(Has(explain("good", "couldn't load plugin.dll, Windows error 9999"), "9999"));
	#ifdef _WIN32
	CHECK(Has(explain("good", "plugin.dll needs another library which is missing"), "aren't on this computer: does-not-exist.dll."));
	CHECK(Has(explain("debug", "plugin.dll needs another library which is missing"), "debug build"));
	#endif
}

static void TestOther(const fs::path& path)
{
	const PluginFolder folder(path);
	Write(path / "zoomer/main.lua", "bxt.command(\"bxt_zoomer_in\", function() end)\nbxt.command('+zoomer', f)");

	CHECK(Has(Explained("Plugin zip can't be loaded: there's no main.lua or plugin.dll in its folder. Move zip-main from it to bxt_plugins.", folder),
		"Move the inner folder \"zip-main\""));
	CHECK(Has(Explained("Plugin both can't be loaded: it has both main.lua and plugin.dll.", folder), "either a script"));
	CHECK(Has(Explained("Plugin new can't be loaded: it needs a newer version of Bunnymod XT.", folder), "newest BunnymodXT-Plugin.dll"));
	CHECK(Has(Explained("Plugin bad name can't be loaded: the folder name can only have letters, digits, - and _.", folder), "\"bad name\""));

	auto text = Explained("PLUGIN CONFLICT: bhop-route and strafe-guide both use bxt_hud_strafe_guide, so only one of them can be loaded.", folder);
	CHECK(Has(text, "\"strafe-guide\" and \"bhop-route\" can't be loaded together"));
	CHECK(Has(text, "Both add bxt_hud_strafe_guide,"));
	CHECK(Has(text, "Type 1 in the console to turn off \"bhop-route\""));

	CHECK(Has(Explained("Unknown command: bxt_zoomer_in", folder), "the plugin \"zoomer\""));
	CHECK(Has(Explained("Unknown command: +zoomer", folder), "the plugin \"zoomer\""));
	CHECK(Has(Explained("Unknown command: bxt_zoomer", folder), "Neither your Bunnymod XT nor a plugin"));
	CHECK(Explained("Unknown command: hello", folder).empty());
	CHECK(Has(Explained("The plugin with the command bxt_zoomer_in isn't loaded.", folder), "bxt_plugins_load zoomer"));
	CHECK(Has(Explained("There's no plugin zomer in C:\\Half-Life\\bxt_plugins", folder), "Did you mean zoomer?"));
	CHECK(Has(Explained("Cbuf_AddText: overflow", folder), "harmless"));
	CHECK(Explained("Loaded plugin zoomer 1.0.", folder).empty());
	CHECK(Explained("Plugins are off. Turn them on with bxt_plugins_enable 1.", folder).empty());
	CHECK(Explained("", folder).empty());

	Write(path / "old.dll", std::string("x\0bxt_plugins_enable\0bxt_plugin_load\0", 38));
	Write(path / "new.dll", std::string("x\0bxt_plugins_enable\0bxt_plugins_load\0", 39));
	CHECK(FindCommands(path / "old.dll") == OLD_COMMANDS);
	CHECK(FindCommands(path / "new.dll") == NEW_COMMANDS);
	CHECK(FindCommands(path / "none.dll") == NEW_COMMANDS);
	text = Explained("Unknown command: bxt_plugin_unload", folder);
	CHECK(Has(text, "It was renamed") && Has(text, "Use bxt_plugins_unload instead"));
	UseCommands(OLD_COMMANDS);
	text = Explained("Unknown command: bxt_plugins_list", folder);
	CHECK(Has(text, "is older") && Has(text, "Use bxt_plugin_list instead"));
	CHECK(Has(Explained("There's no plugin zomer in x", folder), "bxt_plugin_list shows"));
	UseCommands(NEW_COMMANDS);

	CHECK(MissingFeature("[hw dll] Loading big maps on the fly is not available.") == "Loading big maps on the fly");
	CHECK(MissingFeature("bxt_novis has no effect.") == "bxt_novis");
	CHECK(MissingFeature("Loaded plugin camera.").empty());
	CHECK(ExplainDemoCommand("-mlook\n") && ExplainDemoCommand("+strafe 45") && !ExplainDemoCommand("+forward"));

	Write(path / "info.dll", std::string("bxt_plugins_load\0bxt_plugins_info\0", 34));
	CHECK(FindStateCommands(path / "old.dll") == "bxt_plugin_list");
	CHECK(FindStateCommands(path / "new.dll") == "bxt_plugins_list");
	CHECK(FindStateCommands(path / "info.dll") == "bxt_plugins_info all;bxt_plugins_list");

	const auto read = [](std::initializer_list<const char*> lines) {
		ListReader reader;
		for (const auto line : lines)
			reader.Read(line);
		return reader.plugins;
	};
	auto listed = read({ "Plugins are on. Folder: x", "- camera 2.1 by Some One (native): loaded", "    - A description (script): loaded",
		"- plain by Me (script): error, main.lua:2: oops, again",
		"- bad name (script): can't be loaded, the folder name can only have letters, digits, - and _" });
	CHECK(listed.size() == 3);
	CHECK(listed[0].name == "camera" && listed[0].version == "2.1" && listed[0].state == Listed::LOADED);
	CHECK(listed[1].name == "plain" && listed[1].version.empty() && listed[1].state == Listed::FAILED && listed[1].error == "main.lua:2: oops, again");
	CHECK(listed[2].name == "bad name" && listed[2].state == Listed::FAILED && listed[2].unusable);

	listed = read({ "Plugins are off. Turn them on with bxt_plugins_enable 1.", "camera:", "  State: loaded", "  Version: 2.1", "  Author: Some One",
		"  Description: State: error, no", "  Type: native", "  Folder: C:\\Half-Life\\bxt_plugins\\camera",
		"plain:", "  State: error, main.lua:2: oops, again", "  Type: script",
		"bad name:", "  State: can't be loaded, the folder name can only have letters, digits, - and _",
		"resting:", "  State: not loaded, load it with bxt_plugins_load resting", "soon:", "  State: will be loaded in a moment",
		"PLUGIN CONFLICT: a and b both use bxt_c, so only one of them can be loaded.", "Type a number to choose which plugin to disable:",
		"  1 - disable a (loaded now)" });
	CHECK(listed.size() == 5);
	CHECK(listed[0].name == "camera" && listed[0].version == "2.1" && listed[0].state == Listed::LOADED);
	CHECK(listed[1].name == "plain" && listed[1].version.empty() && listed[1].state == Listed::FAILED && listed[1].error == "main.lua:2: oops, again"
		&& !listed[1].unusable);
	CHECK(listed[2].name == "bad name" && listed[2].state == Listed::FAILED && listed[2].unusable);
	CHECK(listed[3].name == "resting" && listed[3].state == Listed::NOT_LOADED);
	CHECK(listed[4].name == "soon" && listed[4].state == Listed::SOON);
}

static void TestPlugin()
{
	game::print_list = [] {
		game::print("Loaded Plugins:\n\n* Debugger\n* soon (will be loaded in a moment)\n\nUnloaded Plugins:\n\n* early (error, see bxt_plugins_info early)\n");
		game::print("* resting\n* twin (error, see bxt_plugins_info twin)\n\n");
		game::print("PLUGIN CONFLICT: other and twin both use bxt_twin, so only one of them can be loaded.\n");
	};
	game::print_info = [] {
		game::print("Debugger:\n  State: loaded\n  Version: 1.0\n  Type: native\n\nearly:\n  State: error, main.lua:1: stack overflow\n");
		game::print("resting:\n  State: not loaded, load it with bxt_plugins_load resting\nsoon:\n  State: will be loaded in a moment\n");
		game::print("stray:\n  State: can't be loaded, there's no main.lua or plugin.dll in its folder\n");
	};
	game::Start();
	game::Frame();
	// The list itself stays hidden.
	CHECK(!Has(game::console, "State: loaded"));
	game::Frame();
	CHECK(Has(game::console, "\"early\" doesn't work"));
	CHECK(!Has(game::console, "stray")); // Nobody tried to load it.

	// Text can come in pieces, and the explanation comes after everything else.
	game::console.clear();
	game::print("Plugin late was turned off because of an error: ");
	game::print("it ran for longer than 250 ms\nNext line\n");
	CHECK(!Has(game::console, "[Debugger]"));
	game::Frame();
	CHECK(game::console.find("Next line") < game::console.find("[Debugger] The plugin \"late\""));

	// Only once.
	game::console.clear();
	game::print("Plugin late was turned off because of an error: it ran for longer than 250 ms\n");
	game::Frame();
	CHECK(!Has(game::console, "[Debugger]"));

	game::cvars["bxt_debug_explain"] = "0";
	game::print("Cbuf_AddText: overflow\n");
	game::Frame();
	CHECK(!Has(game::console, "[Debugger]"));
	game::cvars["bxt_debug_explain"] = "1";

	game::console.clear();
	game::print("bxt_novis has no effect.\nWallhacking is not available.\n");
	game::Frame();
	CHECK(Has(game::console, "don't work here: bxt_novis, Wallhacking."));

	game::console.clear();
	game::demo_command = "+strafe\n";
	game::add_text("+strafe\n"); // From a key.
	game::Frame();
	CHECK(!Has(game::console, "This demo"));
	CHECK(game::read_demo() == 1);
	game::Frame();
	CHECK(Has(game::console, "This demo ran the command +strafe"));

	auto text = game::Typed("bxt_debug");
	CHECK(Has(text, ", version 6153"));
	CHECK(Has(text, "Working: Debugger 1.0\n"));
	CHECK(Has(text, "Not loaded: resting. Load one with bxt_plugins_load <name>."));
	CHECK(Has(text, "Loaded in a moment: soon\n"));
	CHECK(Has(text, "PROBLEM: The plugin \"stray\""));
	CHECK(Has(text, "PROBLEM: The plugin \"early\"") && Has(text, "Error: main.lua:1: stack overflow"));
	CHECK(!Has(text, "State: loaded") && !Has(text, "Loaded Plugins"));
	CHECK(Has(text, "can't be loaded together"));

	CHECK(Has(game::Typed("bxt_debug_what Cbuf_AddText: overflow"), "lost"));
	CHECK(Has(game::Typed("bxt_debug_what hello"), "don't know"));
	CHECK(Has(game::Typed("bxt_debug_what"), "Usage"));

	game::print("rcon_password secret\n");
	CHECK(Has(game::Typed("bxt_debug_report"), "Wrote report.txt"));
	std::string report;
	CHECK(ReadWhole("report.txt", report));
	CHECK(Has(report, "PROBLEM: The plugin \"early\"") && Has(report, "\"late\"") && Has(report, "Next line"));
	CHECK(!Has(report, "secret"));
	fs::remove("report.txt");
	game::Send(BXT_EVENT_UNLOAD);

	// With an older Bunnymod XT.
	game::print_info = nullptr;
	game::print_list = [] {
		game::print("Plugins are on. Folder: x\n- Debugger 1.0 (native): loaded\n- resting (script): not loaded, load it with bxt_plugin_load resting\n");
	};
	game::Start();
	UseCommands(OLD_COMMANDS);
	text = game::Typed("bxt_debug");
	CHECK(Has(text, "Working: Debugger 1.0\n") && Has(text, "Not loaded: resting. Load one with bxt_plugin_load <name>."));
	UseCommands(NEW_COMMANDS);
	game::Send(BXT_EVENT_UNLOAD);

	// Without the function for the console the commands still work.
	game::has_console = false;
	game::Start();
	CHECK(Has(game::console, "can't be explained as they happen"));
	CHECK(Has(game::Typed("bxt_debug"), "couldn't be read"));
	game::Send(BXT_EVENT_UNLOAD);
	game::has_console = true;
}

static void TestCrashText()
{
	using Place = CrashInfo::Place;
	CrashInfo crash;
	std::strcpy(crash.time, "2026-01-31 18:30:00");
	const auto add = [&](Place::Owner owner, const char* name) {
		auto& place = crash.places[crash.count++];
		place.owner = owner;
		std::strcpy(place.name, name);
	};
	const auto write = [&] {
		static char out[32768];
		return std::string(out, WriteCrash(crash, out, sizeof(out)));
	};

	CHECK(Has(write(), "couldn't be found out"));
	crash.kind = CrashInfo::READ;
	crash.address = 0x0C;
	crash.starting = true;
	add(Place::ENGINE, "");
	CHECK(Has(write(), "In the game's engine. No DLL plugin"));
	CHECK(CrashedAtStart(write()).empty());
	add(Place::PLUGIN, "Debugger"); // It's in many calls, because it reads the console.
	CHECK(Has(write(), "In the game's engine. No DLL plugin"));
	add(Place::PLUGIN, "camera");
	auto text = write();
	CHECK(Has(text, "the plugin \"camera\" was probably running") && Has(text, "null pointer") && Has(text, "bxt_plugins_unload camera"));
	CHECK(CrashedAtStart(text) == "camera");
	CHECK(!Has(text, "Game:"));
	crash.game = "Half-Life/gearbox, version 6153";
	CHECK(Has(CrashSummary(write()), "18:30:00.\n  Game: Half-Life/gearbox, version 6153\n  Where: "));
	crash.address = 0x303;
	CHECK(Has(write(), "missing or that the game had already removed"));
	crash.address = 0x0C;

	// Many functions of the game between the crash and the plugin. This was a crash where the plugin did nothing wrong.
	crash.count = 0;
	add(Place::SERVER, "");
	add(Place::SERVER, "");
	add(Place::OTHER_FILE, "msvcrt.dll");
	add(Place::PLUGIN, "camera");
	CHECK(Has(write(), "the plugin \"camera\" was probably running"));
	crash.count = 0;
	for (int i = 0; i < 3; ++i)
		add(Place::SERVER, "");
	add(Place::PLUGIN, "camera");
	text = write();
	CHECK(Has(text, "In the game's server. The plugin \"camera\" ran some time before, but nothing shows that it's the cause.\n"));
	CHECK(!Has(text, "most likely") && Has(text, "bxt_plugins_enable 0") && CrashedAtStart(text).empty());
	CHECK(Has(CrashSummary(text), "What to do") && !Has(CrashSummary(text), "For the author"));

	char small[50];
	CHECK(WriteCrash(crash, small, sizeof(small)) == 49 && std::strlen(small) == 49);

	crash.deleted_weapon = true;
	text = write();
	CHECK(Has(CrashSummary(text), "while it's still falling") && !Has(CrashSummary(text), "camera"));
	CHECK(CrashedAtStart(text).empty());
}

// The code of a game library, where the addresses are positions in it.
static std::string game_code;

static bool ReadCode(uintptr_t address, void* out, size_t size)
{
	if (address > game_code.size() || size > game_code.size() - address)
		return false;
	std::memcpy(out, game_code.data() + address, size);
	return true;
}

static void TestDeletedWeapon()
{
	using Place = CrashInfo::Place;
	const auto crashed = [](CrashInfo::Kind kind, std::initializer_list<std::pair<Place::Owner, uintptr_t>> places) {
		CrashInfo crash;
		crash.kind = kind;
		for (const auto& [owner, address] : places) {
			crash.places[crash.count].owner = owner;
			crash.places[crash.count++].address = address;
		}
		return IsDeletedWeapon(crash, ReadCode);
	};
	const auto put = [](size_t at, std::initializer_list<int> code) {
		for (const auto byte : code)
			game_code[at++] = static_cast<char>(byte);
	};

	game_code.assign(0x400, '\x90');
	// mov ecx, [ecx + 0x480]; test ecx, ecx; je; mov edx, [ecx]; jmp [edx + 0x108]
	put(0x100, { 0x8B, 0x89, 0x80, 4, 0, 0, 0x85, 0xC9, 0x74, 8, 0x8B, 0x11, 0xFF, 0xA2, 8, 1, 0, 0 });
	// mov ecx, [esi + 0x480]; test ecx, ecx; je; mov eax, [ecx]; call [eax + 0x10C]
	put(0x200, { 0x8B, 0x8E, 0x80, 4, 0, 0, 0x85, 0xC9, 0x74, 8, 0x8B, 1, 0xFF, 0x90, 0xC, 1, 0, 0 });
	// call 0xF0, call 0x300
	put(0x280, { 0xE8, 0x6B, 0xFE, 0xFF, 0xFF, 0xE8, 0x76, 0, 0, 0 });

	// The weapon has no functions anymore.
	CHECK(crashed(CrashInfo::READ, { { Place::SERVER, 0x10A } }));
	CHECK(crashed(CrashInfo::READ, { { Place::SERVER, 0x10C } }));
	CHECK(crashed(CrashInfo::EXECUTE, { { Place::UNKNOWN, 0 }, { Place::SERVER, 0x212 } }));
	// Its function finds no owner. The player's function calls it, or jumps to it.
	CHECK(crashed(CrashInfo::READ, { { Place::SERVER, 0x380 }, { Place::SERVER, 0x212 } }));
	CHECK(crashed(CrashInfo::READ, { { Place::SERVER, 0x380 }, { Place::SERVER, 0x285 } }));

	// Other crashes.
	CHECK(!crashed(CrashInfo::READ, {}));
	CHECK(!crashed(CrashInfo::READ, { { Place::SERVER, 0x100 } }));
	CHECK(!crashed(CrashInfo::READ, { { Place::SERVER, 0x112 } }));
	CHECK(!crashed(CrashInfo::READ, { { Place::SERVER, 0x380 }, { Place::SERVER, 0x28A } }));
	CHECK(!crashed(CrashInfo::READ, { { Place::SERVER, 0x380 }, { Place::SERVER, 0x390 }, { Place::SERVER, 0x212 } }));
	CHECK(!crashed(CrashInfo::READ, { { Place::PLUGIN, 0x380 }, { Place::SERVER, 0x212 } }));
	CHECK(!crashed(CrashInfo::DIVISION, { { Place::SERVER, 0x380 }, { Place::SERVER, 0x212 } }));
	CHECK(!crashed(CrashInfo::READ, { { Place::SERVER, 0x9000 }, { Place::SERVER, 0x9100 } }));
	CHECK(!crashed(CrashInfo::READ, { { Place::SERVER, 2 }, { Place::SERVER, 3 } }));
}

#ifdef _WIN32
static int BXT_CALL GameFunction(int* value)
{
	return *value;
}

// Lets an instruction that reads "[eax]" go on.
static LONG CALLBACK Repair(EXCEPTION_POINTERS* pointers)
{
	pointers->ContextRecord->Eax = reinterpret_cast<uintptr_t>(&failures);
	return EXCEPTION_CONTINUE_EXECUTION;
}

// This is a new process, because it doesn't survive.
static int Crash(const std::string& kind)
{
	SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
	game::Start();
	const auto path = fs::current_path().parent_path() / "crasher" / "plugin.dll";
	const auto library = LoadLibraryW(path.wstring().c_str());
	if (!library)
		return 1;
	typedef int (BXT_CALL* Function)();
	const auto get = [&](const char* name) { return reinterpret_cast<Function>(GetProcAddress(library, name)); };

	if (kind != "Read")
		game::Frame();
	game::print("The last line\n");
	if (kind == "Unloaded") {
		const auto function = get("Nothing");
		function();
		game::Send(BXT_EVENT_PLUGIN_UNLOAD, "crasher");
		FreeLibrary(library);
		return function();
	}
	if (kind == "Give")
		return reinterpret_cast<int (BXT_CALL*)(int (BXT_CALL*)(int*))>(get("Give"))(GameFunction);
	if (kind == "Game")
		return GameFunction(nullptr);
	if (kind == "Exit") {
		// Something that isn't a crash.
		const auto handler = AddVectoredExceptionHandler(0, Repair);
		#ifdef _MSC_VER
		__asm { xor eax, eax }
		__asm { mov eax, [eax] }
		#else
		__asm__ volatile("xorl %%eax, %%eax; movl (%%eax), %%eax" ::: "eax");
		#endif
		RemoveVectoredExceptionHandler(handler);
		const bool before = fs::exists("crash-new.txt");
		game::Frame();
		const bool soon = fs::exists("crash-new.txt");
		Sleep(2200);
		game::Frame();
		return before && soon && !fs::exists("crash-new.txt") ? 42 : 1;
	}
	return get(kind.c_str())();
}

static DWORD RunCrash(const std::string& kind)
{
	char program[1024];
	GetModuleFileNameA(NULL, program, sizeof(program));
	auto line = '"' + std::string(program) + "\" " + kind + " -game \"C:\\My Games\\gearbox\"";
	STARTUPINFOA startup = {};
	startup.cb = sizeof(startup);
	PROCESS_INFORMATION process;
	if (!CreateProcessA(program, &line[0], NULL, NULL, FALSE, 0, NULL, NULL, &startup, &process))
		return 0;
	DWORD code = 0;
	if (WaitForSingleObject(process.hProcess, 60000) != WAIT_OBJECT_0)
		TerminateProcess(process.hProcess, 0);
	GetExitCodeProcess(process.hProcess, &code);
	CloseHandle(process.hThread);
	CloseHandle(process.hProcess);
	return code;
}

static void TestCrashes()
{
	const auto run = [](const std::string& kind, const std::vector<std::string>& expected) {
		fs::remove("crash-new.txt");
		RunCrash(kind);
		std::string report;
		CHECK(ReadWhole("crash-new.txt", report));
		for (const auto& text : expected) {
			CHECK(Has(report, text));
			if (!Has(report, text))
				std::cout << kind << " should have \"" << text << "\":\n" << report << '\n';
		}
	};
	run("Read", { "In the plugin \"crasher\".", "use something that doesn't exist", "while the game was starting", "Crashed at the start: crasher",
		"at the address 0x0000000C", "crasher + 0x", "The last line", "gearbox, version 6153" });
	run("Write", { "In the plugin \"crasher\".", "change memory that isn't there" });
	run("Call", { "the plugin \"crasher\" was probably running", "called a function that doesn't exist" });
	run("Divide", { "In the plugin \"crasher\".", "divided a number by zero" });
	run("Overflow", { "In the plugin \"crasher\".", "without an end" });
	run("Give", { "the plugin \"crasher\" was probably running" });
	run("Unloaded", { "In the plugin \"crasher\", after it was unloaded.", "didn't undo all its changes" });
	run("Game", { "No DLL plugin was found in the crash" });

	// The next start shows it, and keeps the report.
	game::Start();
	game::Frame();
	CHECK(Has(game::console, "[Debugger] The game crashed on 20"));
	CHECK(!fs::exists("crash-new.txt"));
	CHECK(std::distance(fs::directory_iterator("crashes"), fs::directory_iterator()) == 1);
	game::Send(BXT_EVENT_UNLOAD);
	game::Start();
	game::Frame();
	CHECK(!Has(game::console, "The game crashed"));
	CHECK(Has(game::Typed("bxt_debug_crash"), "The game crashed on 20"));
	game::Send(BXT_EVENT_UNLOAD);
	fs::remove_all("crashes");

	CHECK(RunCrash("Exit") == 42);
}
#endif

static std::string Contents(const fs::path& file)
{
	std::string contents;
	ReadWhole(file, contents);
	return contents;
}

static void TestLogFiles(const fs::path& path)
{
	CHECK(LooksLikeError("ERROR: couldn't open sound/x.wav") && LooksLikeError("Host_Error: x") && !LooksLikeError("Loaded plugin camera."));
	CHECK(Now().size() == 19);

	constexpr size_t MOST = 1000;
	{
		LogFiles logs(path / "logs");
		logs.Write("camera", "first\n", MOST);
		logs.Write("general", "other\n", MOST);
		logs.Write("camera", "second\n", MOST);
	}
	CHECK(Contents(path / "logs/camera.txt") == "first\nsecond\n");
	CHECK(Contents(path / "logs/general.txt") == "other\n");

	// It's added to an earlier file, and a full one is kept once.
	const std::string line = std::string(99, 'x') + '\n';
	{
		LogFiles logs(path / "logs");
		for (int i = 0; i < 25; ++i)
			logs.Write("camera", line, MOST);
		CHECK(!logs.Failed());
	}
	const auto now = Contents(path / "logs/camera.txt"), old = Contents(path / "logs/camera-old.txt");
	CHECK(!now.empty() && now.size() <= MOST && !old.empty() && old.size() <= MOST);
	CHECK(std::distance(fs::directory_iterator(path / "logs"), fs::directory_iterator()) == 3);

	// Where a folder can't be made.
	Write(path / "file", "");
	{
		LogFiles logs(path / "file");
		logs.Write("camera", line, MOST);
		std::this_thread::sleep_for(std::chrono::milliseconds(500));
		CHECK(logs.Failed());
	}

	Repeats repeats;
	CHECK(repeats.IsNew("camera", "oops") && !repeats.IsNew("camera", "oops") && !repeats.IsNew("camera", "oops"));
	CHECK(repeats.IsNew("general", "oops") && repeats.IsNew("camera", "other"));
	const auto lines = repeats.Finish();
	CHECK(lines.size() == 1 && Has(lines.at("camera"), "Happened 2 more times: oops\n"));
	CHECK(repeats.IsNew("camera", "oops"));
}

static void TestTimes()
{
	FrameTimes times;
	bxt_plugin_times a = { 5, 0, 0, 0, 0 }, b = {}, c = {};
	const auto frame = [&](double seconds) {
		times.AddPlugin(0, "a", a);
		times.AddPlugin(1, "b", b);
		times.AddFrame(seconds, 2);
	};
	// What was used before the start doesn't count.
	frame(0.01);
	CHECK(times.Plugins()[0].sum.All() == 0);
	for (int i = 0; i < 99; ++i) {
		a.hud += 0.001;
		b.frame += 0.0005;
		b.commands += 0.0005;
		frame(0.01);
		CHECK(!times.IsSlow());
	}
	CHECK(Has(times.Summary(), "100 fps, a frame took 10.00 ms, the slowest 10.00 ms. All plugins together took 1.98 ms of it."));
	CHECK(Has(times.Summary(times.Plugins()[1]), "Took 0.99 ms in a frame, the slowest 1.00 ms. HUD 0.00, world 0.00, frame 0.50, commands and other events 0.50"));

	b.world += 0.03;
	frame(0.045);
	CHECK(times.IsSlow());
	CHECK(times.SlowFrame() == "SLOW FRAME: 45.00 ms, usually 10.00 ms. b 30.00 ms, everything else 15.00 ms.");
	CHECK(times.SlowPlugin(times.Plugins()[0]).empty());
	CHECK(Has(times.SlowPlugin(times.Plugins()[1]), "the plugin took 30.00 ms, usually 0.99 ms. HUD 0.00, world 30.00"));
	CHECK(times.ScreenLines().size() == 3 && Has(times.ScreenLines()[1], "b: ") && Has(times.ScreenLines()[2], "a: "));

	// Not too many of them.
	int listed = 1;
	for (int i = 0; i < 30; ++i) {
		frame(0.2);
		listed += times.IsSlow();
	}
	CHECK(listed == 10 && Has(times.Summary(), "slow frames, and only the first 10 are listed"));
	times.Reset();
	CHECK(times.Seconds() == 0 && times.Summary().empty());

	// Plugins come and go, and start from zero when they are loaded again.
	const auto two = [&](const char* first, bxt_plugin_times& x, const char* second, bxt_plugin_times& y) {
		times.AddPlugin(0, first, x);
		times.AddPlugin(1, second, y);
		times.AddFrame(0.01, 2);
	};
	two("b", b, "c", c);
	CHECK(times.Plugins().size() == 2 && times.Plugins()[0].name == "b" && times.Plugins()[0].last.All() == 0 && times.Plugins()[1].name == "c");
	c.hud = 0.002;
	two("b", b, "c", c);
	CHECK(times.Plugins()[1].last.hud == 0.002);
	b = { 0.001, 0, 0, 0, 0 };
	two("b", b, "c", c);
	CHECK(times.Plugins()[0].last.hud == 0.001 && times.Plugins()[1].last.All() == 0);
	two("c", c, "b", b);
	CHECK(times.Plugins().size() == 2 && times.Plugins()[0].name == "c" && times.Plugins()[1].name == "b");
	times.AddFrame(0.01, 0);
	CHECK(times.Plugins().empty());

	// Loading a map isn't a slow frame.
	times.Start();
	for (int i = 0; i < 100; ++i)
		times.AddFrame(0.01, 0);
	times.AddFrame(0.04, 0, true);
	CHECK(!times.IsSlow());
	CHECK(Has(times.Summary(), "the slowest 10.00 ms. Maps were loaded 1 time, in 40.00 ms."));
	times.AddFrame(0.05, 0, true);
	CHECK(!times.IsSlow() && Has(times.Summary(), "Maps were loaded 2 times, in at most 50.00 ms."));
	times.AddFrame(0.05, 0);
	CHECK(times.IsSlow());
	times.Reset();
	times.AddFrame(0.01, 0);
	CHECK(!Has(times.Summary(), "Maps"));

	// With fps_max a frame can be long on purpose.
	times.Start();
	int slow = 0;
	const auto run = [&](double fps_max, double seconds, int count) {
		for (int i = 0; i < count; ++i) {
			times.SetFpsMax(fps_max);
			times.AddFrame(seconds, 0);
			slow += times.IsSlow();
		}
	};
	run(100, 0.01, 100);
	CHECK(Has(times.Summary(), "fps_max was 100."));
	run(19.99, 0.05003, 20);
	run(4, 0.25019, 3);
	run(100, 0.25019, 1); // It started before the change.
	run(100, 0.01, 5);
	CHECK(slow == 0 && Has(times.Summary(), "fps_max was changed between 4 and 100."));
	run(100, 0.05, 1);
	CHECK(slow == 1 && Has(times.SlowFrame(), "SLOW FRAME: 50.00 ms, usually 10.00 ms with fps_max 100."));
	run(19.99, 0.05, 1);
	run(19.99, 0.2, 1);
	CHECK(slow == 2 && Has(times.SlowFrame(), "with fps_max 19.99."));
	times.Reset();
	run(1000, 0.002, 200);
	CHECK(slow == 2 && Has(times.Summary(), "fps_max was 1000."));
	run(0, 0.05, 1);
	CHECK(slow == 3 && !Has(times.SlowFrame(), "fps_max"));
}

// The logs in the whole plugin.
static void TestLogs()
{
	fs::remove_all("logs");
	fs::create_directories("../late");
	game::print_info = [] { game::print("late:\n  State: error, main.lua:1: early mistake\n"); };
	game::print_list = [] {};
	game::Start();
	game::print("Plugin late was turned off because of an error: main.lua:2: stack overflow\n");
	game::Frame();
	game::Frame();
	CHECK(!fs::exists("logs") && !game::measuring && game::drawn.empty());

	game::console.clear();
	game::times = { { "Debugger", {} }, { "late", {} } };
	game::cvars["bxt_debug_log"] = "1";
	game::Frame();
	game::Frame();
	CHECK(game::measuring && Has(game::console, "The logs are in bxt_plugins/Debugger/logs."));

	const std::string mistake = "Plugin late was turned off because of an error: main.lua:3: attempt to index nil with 'origin'\n";
	for (int i = 0; i < 4; ++i)
		game::print(mistake.c_str());
	game::printing = "late";
	game::print("late: couldn't open x.txt\n");
	game::print("late: hello\n");
	game::printing = nullptr;
	game::print("ERROR: the password is hunter2\nCouldn't find sprites/x.spr\nNothing special\n");
	game::Frame();

	// With one slow frame. The summary for these is written when the log ends.
	const auto slept = [](int milliseconds) {
		std::this_thread::sleep_for(std::chrono::milliseconds(milliseconds));
		game::times[1].second.hud += milliseconds / 2000.0;
		game::Frame();
	};
	for (int i = 0; i < 60; ++i)
		slept(1);
	slept(100);
	game::Send(BXT_EVENT_UNLOAD);

	const auto late = Contents("logs/late.txt"), general = Contents("logs/general.txt");
	CHECK(Has(late, "early mistake") || Has(late, "The plugin \"late\""));
	CHECK(Has(late, "[no map] Plugin late was turned off"));
	CHECK(Has(late, "Why: The script wants \"origin\""));
	CHECK(Has(late, "Happened 3 more times: Plugin late"));
	CHECK(Has(late, "couldn't open x.txt") && !Has(late, "hello"));
	CHECK(Has(late, "SLOW FRAME: the plugin took 50.00 ms"));
	CHECK(Has(late, "Took ") && Has(late, "in a frame, the slowest"));
	CHECK(Has(general, "The log was turned on.") && Has(general, "The log was turned off.") && Has(general, ", version 6153"));
	CHECK(Has(general, "Couldn't find sprites/x.spr") && !Has(general, "Nothing special") && !Has(general, "hunter2"));
	CHECK(Has(general, "SLOW FRAME: ") && Has(general, "late 50.00 ms") && Has(general, " fps, a frame took "));
	if (failures)
		std::cout << "late.txt:\n" << late << "general.txt:\n" << general;

	// The numbers on the screen, without files.
	fs::remove_all("logs");
	game::times = { { "late", {} } };
	game::Start();
	game::cvars["bxt_debug_times"] = "1";
	game::Frame();
	slept(300);
	slept(300);
	game::drawn.clear();
	game::Send(BXT_EVENT_HUD);
	CHECK(game::drawn.size() == 2 && Has(game::drawn[0], " fps, ") && Has(game::drawn[1], "late: "));
	game::cvars["bxt_debug_times"] = "0";
	game::Frame();
	game::drawn.clear();
	game::Send(BXT_EVENT_HUD);
	CHECK(game::drawn.empty() && !game::measuring && !fs::exists("logs"));
	game::Send(BXT_EVENT_UNLOAD);

	// How much this plugin slows the game down.
	game::times.clear();
	for (int i = 0; i < 10; ++i)
		game::times.push_back({ "plugin-" + std::to_string(i), {} });
	for (const bool on : { false, true }) {
		game::Start();
		game::cvars["bxt_debug_log"] = game::cvars["bxt_debug_times"] = on ? "1" : "0";
		for (int i = 0; i < 100; ++i)
			game::Frame();
		constexpr int FRAMES = 100000;
		const auto start = std::chrono::steady_clock::now();
		for (int i = 0; i < FRAMES; ++i) {
			for (auto& time : game::times)
				time.second.hud += 0.0001;
			game::Send(BXT_EVENT_FRAME);
			game::Send(BXT_EVENT_HUD);
			game::drawn.clear();
		}
		const std::chrono::duration<double, std::micro> time = std::chrono::steady_clock::now() - start;
		std::cout << "With the log and the times " << (on ? "on" : "off") << ", a frame takes " << time.count() / FRAMES << " microseconds.\n";
		game::Send(BXT_EVENT_UNLOAD);
	}
	fs::remove_all("logs");
	fs::remove_all("../late");
	game::times.clear();
}

int main(int argc, char** argv)
{
	// Files are written to the folder of this program, like the plugin does.
	fs::current_path(fs::absolute(fs::u8path(argv[0])).parent_path());
	#ifdef _WIN32
	if (argc > 1)
		return Crash(argv[1]);
	#endif

	const auto path = fs::temp_directory_path() / "bxt-debugger-tests";
	fs::remove_all(path);
	TestScripts(path);
	TestLibraries(path);
	TestOther(path);
	TestLogFiles(path);
	fs::remove_all(path);
	TestTimes();
	TestPlugin();
	TestLogs();
	TestCrashText();
	TestDeletedWeapon();
	#ifdef _WIN32
	TestCrashes();
	#endif

	std::cout << checks << " checks, " << failures << " failures\n";
	return failures ? 1 : 0;
}
