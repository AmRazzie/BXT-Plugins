#include <cstdarg>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <string>
#include <thread>
#include <vector>

#include <bxt_plugin.h>
#include <hlsdk.hpp>

#include "filters.hpp"
#include "lines.hpp"

using namespace console;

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

static std::string Read(const std::filesystem::path& path)
{
	std::ifstream file(path);
	return { std::istreambuf_iterator<char>(file), {} };
}

static void TestMatches()
{
	CHECK(Matches("Cbuf_AddText: overflow", "Cbuf_AddText: overflow"));
	CHECK(Matches("xx cbuf_addtext: OVERFLOW yy", "Cbuf_AddText: overflow"));
	CHECK(!Matches("Cbuf_AddText", "Cbuf_AddText: overflow"));
	CHECK(!Matches("", "a"));
	CHECK(Matches("Unknown command: bxt_foo", "unknown*bxt_"));
	CHECK(Matches("Unknown command: bxt_foo", "*command*"));
	CHECK(Matches("ab", "a*b"));
	CHECK(!Matches("ba", "a*b"));
	// The parts can't use the same letters.
	CHECK(!Matches("aba", "ab*ba"));
	CHECK(Matches("abba", "ab**ba"));
	CHECK(Matches("\xe4\xf6", "\xf6"));
}

static void TestFilters(const std::filesystem::path& path)
{
	using Result = Filters::Result;
	{
		Filters filters(path);
		CHECK(filters.All().empty() && !filters.Hides("anything"));
		CHECK(!std::filesystem::exists(path));
		CHECK(filters.Add("") == Result::INVALID && filters.Add(" * ") == Result::INVALID);
		CHECK(filters.Add("a\nb") == Result::INVALID);
		CHECK(filters.Add("//BXTD0") == Result::OK && filters.Add("one two ") == Result::OK && filters.Add("3") == Result::OK);
		CHECK(filters.Add("ONE two ") == Result::EXISTS);
		CHECK(Read(path) == "//BXTD0\none two \n3\n");
		CHECK(filters.Hides("x one two x") && filters.Hides("one two 3") && !filters.Hides("one"));
		CHECK(filters.All()[1].hidden == 2 && filters.All()[2].hidden == 0);
	}
	{
		Filters filters(path);
		CHECK(filters.All().size() == 3 && filters.All()[1].text == "one two " && filters.All()[1].hidden == 0);
		std::string removed;
		CHECK(filters.Remove("4", removed) == Result::NOT_FOUND && filters.Remove("0", removed) == Result::NOT_FOUND);
		CHECK(filters.Remove("", removed) == Result::NOT_FOUND);
		CHECK(filters.Remove("99999999999999", removed) == Result::NOT_FOUND);
		CHECK(filters.Remove("//bxtd0", removed) == Result::OK && removed == "//BXTD0");
		// There are only two left, so this is the text.
		CHECK(filters.Remove("3", removed) == Result::OK && removed == "3");
		CHECK(filters.Remove("1", removed) == Result::OK && removed == "one two ");
		CHECK(filters.All().empty() && Read(path).empty());
	}
	std::ofstream(path, std::ios::binary) << "one\r\n\r\n*\r\nONE\r\ntwo";
	{
		Filters filters(path);
		CHECK(filters.All().size() == 2 && filters.All()[0].text == "one" && filters.All()[1].text == "two");
		CHECK(filters.Clear() == Result::OK && Read(path).empty());
	}
	Filters nowhere(path / "missing" / "filters.txt");
	CHECK(nowhere.Add("one") == Result::NOT_SAVED && nowhere.Hides("one"));
	std::filesystem::remove(path);
}

static void TestLines()
{
	std::vector<std::string> output;
	std::vector<std::string> asked;
	Lines lines([&](const std::string& line) { asked.push_back(line); return line.find("bad") != std::string::npos; },
		[&](const std::string& text) { output.push_back(text); });
	const auto check = [&](const std::vector<std::string>& expected) {
		CHECK(output == expected);
		output.clear();
	};

	lines.Print("");
	lines.Print("good\n");
	check({ "good\n" });
	lines.Print("bad\n");
	check({});
	lines.Print("one\nbad\n\ntwo\n");
	check({ "one\n\ntwo\n" });

	// A line in pieces, also when the text is split.
	lines.Print("x b");
	check({});
	lines.Print("ad x\ny");
	check({});
	lines.Print("\n");
	check({ "y\n" });

	// The rest of a line goes where its start went.
	lines.Print("Loading");
	lines.Flush();
	check({ "Loading" });
	lines.Flush();
	check({});
	lines.Print("... bad\nnext\n");
	check({ "... bad\nnext\n" });
	lines.Print("bad");
	lines.Flush();
	lines.Print(" more");
	lines.Flush();
	lines.Print(" end\nnext\n");
	check({ "next\n" });

	// Colors stay, and the filters don't see them.
	asked.clear();
	lines.Print("\x02one\nbad\ntwo\n");
	check({ "\x02one\ntwo\n" });
	CHECK(asked[0] == "one");
	lines.Print("start");
	lines.Print("\x01" "chat\n");
	check({ "start", "\x01" "chat\n" });
	lines.Print("\x01" "bad\n");
	check({});
	lines.Print("plain\n");
	check({ "plain\n" });

	// Long text.
	lines.Print(std::string(2500, 'a') + "\n");
	CHECK(output.size() == 3 && output[0].size() == 1000 && output[2] == std::string(500, 'a') + "\n");
	output.clear();
	lines.Print(std::string(1200, 'a'));
	CHECK(output.size() == 2);
	output.clear();
	lines.Print("bad\n");
	check({ "bad\n" });
}

// The game: what it shows, and what the plugin has asked for.
static std::string shown, shown_developer;
static float developer_value = 0;
static std::map<std::string, std::string> cvars;
static std::map<std::string, bxt_command_fn> commands;
static std::map<int, bxt_event_fn> events;
static cl_enginefunc_t functions;
static bool client_loaded = false;
static bool bxt_uses_same_function = true;
using PrintFunction = void (__cdecl*)(char*, ...);
static PrintFunction printf_detour, dprintf_detour;
static void (__cdecl* add_text)(const char*);
static std::string queue;

#define FORMAT(text) \
	char text[4096]; \
	va_list arguments; \
	va_start(arguments, format); \
	vsnprintf(text, sizeof(text), format, arguments); \
	va_end(arguments)

static void __cdecl EnginePrintf(char* format, ...)
{
	FORMAT(text);
	shown += text;
}

// Like in the game, where it can use the other function.
static void __cdecl EngineDPrintf(char* format, ...)
{
	FORMAT(text);
	if (developer_value) {
		shown_developer += text;
		(printf_detour ? printf_detour : EnginePrintf)(const_cast<char*>("%s"), text);
	}
}

static int BXT_CALL FakeHook(bxt_plugin*, void* target, void* detour, void** original)
{
	*original = target;
	(target == reinterpret_cast<void*>(&EnginePrintf) ? printf_detour : dprintf_detour) = reinterpret_cast<PrintFunction>(detour);
	return 1;
}

static bxt_api MakeApi()
{
	bxt_api api{};
	api.version = 3;
	api.print = [](bxt_plugin*, const char* text) {
		(printf_detour && bxt_uses_same_function ? printf_detour : EnginePrintf)(const_cast<char*>("%s"), text);
	};
	api.on = [](bxt_plugin*, bxt_event event, bxt_event_fn function, void*) { events[event] = function; };
	api.command = [](bxt_plugin*, const char* name, bxt_command_fn function, void*) { commands[name] = function; return 1; };
	api.cvar = [](bxt_plugin*, const char* name, const char* value) {
		return reinterpret_cast<bxt_cvar*>(&cvars.emplace(name, value).first->second);
	};
	api.cvar_float = [](bxt_plugin*, bxt_cvar* cvar) { return std::stof(*reinterpret_cast<std::string*>(cvar)); };
	api.get_interface = [](bxt_plugin*, const char* name) -> void* {
		return client_loaded && std::string(name) == "cl_enginefuncs" ? &functions : nullptr;
	};
	api.hook = FakeHook;
	api.hook_bxt = [](bxt_plugin*, const char* name, void* detour, void** next) {
		CHECK(std::string(name) == "engine:Cbuf_AddText");
		add_text = reinterpret_cast<void (__cdecl*)(const char*)>(detour);
		*next = reinterpret_cast<void*>(+[](const char* text) { queue += text; });
		return 1;
	};
	return api;
}

static std::string Run(const std::string& name, const std::vector<const char*>& arguments = {})
{
	shown.clear();
	commands.at(name)(nullptr, static_cast<int>(arguments.size()), arguments.data(), nullptr);
	return shown;
}

static std::string Game(const char* text)
{
	shown.clear();
	printf_detour(const_cast<char*>("%s"), text);
	return shown;
}

static void TestQueue()
{
	const auto add = [](const char* text) {
		queue.clear();
		add_text(text);
		return queue;
	};
	CHECK(add("//BXTD0abc;def").empty());
	CHECK(add("//BXTD0").empty());
	CHECK(add("//BXTD0abc\nmap c1a0\n") == "\nmap c1a0\n");
	CHECK(add("\n") == "\n");
	CHECK(add("") == "");
	CHECK(add("//BXTD") == "//BXTD");
	CHECK(add("-attack") == "-attack");
	CHECK(add("say //BXTD0") == "say //BXTD0");
}

static void TestPlugin()
{
	static const auto api = MakeApi();
	functions.Con_Printf = EnginePrintf;
	functions.Con_DPrintf = EngineDPrintf;
	functions.pfnGetCvarFloat = [](char*) { return developer_value; };

	bxt_api old = api;
	old.version = 2;
	CHECK(!bxt_plugin_main(&old, nullptr));
	CHECK(bxt_plugin_main(&api, nullptr));
	CHECK(!printf_detour && commands.size() == 4);
	TestQueue();
	client_loaded = true;
	const auto frame = [] { events[BXT_EVENT_FRAME](nullptr, nullptr, nullptr); };
	frame();
	CHECK(printf_detour && dprintf_detour);

	// Without filters nothing changes.
	CHECK(Run("bxt_console_filter_list").find("no filters") != std::string::npos);
	CHECK(Game("Cbuf_AddText: overflow\n") == "Cbuf_AddText: overflow\n");
	CHECK(Game("100%d %s\n") == "100%d %s\n");
	CHECK(Game("part") == "part");
	shown.clear();
	printf_detour(const_cast<char*>("%d %.2f %s\n"), 5, 1.5, "x");
	CHECK(shown == "5 1.50 x\n");

	CHECK(Run("bxt_console_filter_add").find("Usage") != std::string::npos);
	CHECK(Run("bxt_console_filter_add", { "Cbuf_AddText", ":", "overflow" }).find("Usage") != std::string::npos);
	CHECK(Run("bxt_console_filter_add", { "Cbuf_AddText: overflow" }) == "Hiding lines with \"Cbuf_AddText: overflow\".\n");
	CHECK(Run("bxt_console_filter_add", { "cbuf_addtext: overflow" }).find("already") != std::string::npos);
	CHECK(Run("bxt_console_filter_add", { "*" }).find("everything") != std::string::npos);
	for (int i = 0; i < 339; ++i)
		CHECK(Game("Cbuf_AddText: overflow\n").empty());
	CHECK(Game("Playing demo from run_1.dem.\n") == "Playing demo from run_1.dem.\n");
	CHECK(Run("bxt_console_filter_list") == "1. \"Cbuf_AddText: overflow\", hidden 339 times\n");

	// The start of a line is printed at the end of the frame, or before the plugin's own messages.
	CHECK(Game("part").empty());
	frame();
	CHECK(shown == "part");
	CHECK(Game("rest\n") == "rest\n");
	CHECK(Game("part ").empty());
	CHECK(Run("bxt_console_filter_list").compare(0, 8, "part 1. ") == 0);
	Game("\n");

	// Messages for developers.
	shown.clear();
	dprintf_detour(const_cast<char*>("%s"), "Cbuf_AddText: overflow\n");
	CHECK(shown_developer.empty() && Run("bxt_console_filter_list").find("339") != std::string::npos);
	developer_value = 1;
	Game("first ");
	dprintf_detour(const_cast<char*>("%s"), "Cbuf_AddText: overflow\n");
	dprintf_detour(const_cast<char*>("second %d\n"), 2);
	CHECK(shown == "first second 2\n" && shown_developer == "second 2\n");
	Game("\n");
	CHECK(Run("bxt_console_filter_list").find("340") != std::string::npos);

	// Other threads don't touch the filters.
	shown.clear();
	std::thread([] { printf_detour(const_cast<char*>("Cbuf_AddText: overflow\n")); }).join();
	CHECK(shown == "Cbuf_AddText: overflow\n");

	cvars["bxt_console_filter"] = "0";
	CHECK(Game("Cbuf_AddText: overflow\n") == "Cbuf_AddText: overflow\n");
	CHECK(Run("bxt_console_filter_list").find("Filtering is off") != std::string::npos);
	cvars["bxt_console_filter"] = "1";

	// If the engine prints with another function than the client library.
	bxt_uses_same_function = false;
	CHECK(Run("bxt_console_filter_list").find("Please report") != std::string::npos);
	bxt_uses_same_function = true;

	CHECK(Run("bxt_console_filter_remove", { "2" }).find("no filter") != std::string::npos);
	CHECK(Run("bxt_console_filter_remove", { "1" }).find("again") != std::string::npos);
	CHECK(Game("Cbuf_AddText: overflow\n") == "Cbuf_AddText: overflow\n");
	Run("bxt_console_filter_add", { "one" });
	CHECK(Run("bxt_console_filter_clear") == "Removed all filters.\n" && Game("one\n") == "one\n");

	Run("bxt_console_filter_add", { "one" });
	Game("wait");
	events[BXT_EVENT_UNLOAD](nullptr, nullptr, nullptr);
	CHECK(shown == "wait" && Game("one\n") == "one\n");
	commands["bxt_console_filter_clear"](nullptr, 0, nullptr, nullptr);
}

int main()
{
	TestMatches();
	TestFilters(std::filesystem::temp_directory_path() / "bxt-console-tests-filters.txt");
	TestLines();
	TestPlugin();
	std::cout << checks - failures << " of " << checks << " checks passed\n";
	return failures != 0;
}
