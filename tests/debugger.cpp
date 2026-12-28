#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include <hlsdk.hpp>

#include <bxt_plugin.h>

#include "crash.hpp"
#include "explain.hpp"
#include "plugins.hpp"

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
	static std::string explain;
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
	static bxt_cvar* BXT_CALL CVar(bxt_plugin*, const char*, const char* value)
	{
		explain = value;
		return reinterpret_cast<bxt_cvar*>(&explain);
	}
	static float BXT_CALL CVarFloat(bxt_plugin*, bxt_cvar*) { return static_cast<float>(std::atof(explain.c_str())); }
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
		api.version = 5;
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

	game::explain = "0";
	game::print("Cbuf_AddText: overflow\n");
	game::Frame();
	CHECK(!Has(game::console, "[Debugger]"));
	game::explain = "1";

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
	CHECK(Has(text, "Version of the game: 6153"));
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
	CHECK(Has(CrashSummary(text), "What to do") && !Has(CrashSummary(text), "For the author"));

	char small[50];
	CHECK(WriteCrash(crash, small, sizeof(small)) == 49 && std::strlen(small) == 49);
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
	auto line = '"' + std::string(program) + "\" " + kind;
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
		"at the address 0x0000000C", "crasher + 0x", "The last line" });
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

int main(int argc, char** argv)
{
	// Files are written to the folder of this program, like the plugin does.
	fs::current_path(fs::absolute(fs::u8path(argv[0])).parent_path());
	#ifdef _WIN32
	if (argc == 2)
		return Crash(argv[1]);
	#endif

	const auto path = fs::temp_directory_path() / "bxt-debugger-tests";
	fs::remove_all(path);
	TestScripts(path);
	TestLibraries(path);
	TestOther(path);
	fs::remove_all(path);
	TestPlugin();
	TestCrashText();
	#ifdef _WIN32
	TestCrashes();
	#endif

	std::cout << checks << " checks, " << failures << " failures\n";
	return failures ? 1 : 0;
}
