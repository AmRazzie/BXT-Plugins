#include <algorithm>
#include <chrono>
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
#include "HLSDK/common/cvardef.h"
#include "HLSDK/public/keydefs.h"

#include "earlier.hpp"
#include "filters.hpp"
#include "lines.hpp"
#include "record.hpp"
#include "typed.hpp"
#include "window.hpp"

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

static bool new_console = false;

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
		CHECK(filters.All().empty() && !filters.Match("anything"));
		CHECK(!std::filesystem::exists(path));
		CHECK(filters.Add("") == Result::INVALID && filters.Add(" * ") == Result::INVALID);
		CHECK(filters.Add("a\nb") == Result::INVALID);
		CHECK(filters.Add("//BXTD0") == Result::OK && filters.Add("one two ") == Result::OK && filters.Add("3") == Result::OK);
		CHECK(filters.Add("ONE two ") == Result::EXISTS);
		CHECK(Read(path) == "//BXTD0\none two \n3\n");
		CHECK(filters.Match("x one two x") && filters.Match("one two 3") && !filters.Match("one"));
		CHECK(filters.All()[1].count == 2 && filters.All()[2].count == 0);
	}
	{
		Filters filters(path);
		CHECK(filters.All().size() == 3 && filters.All()[1].text == "one two " && filters.All()[1].count == 0);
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
	CHECK(nowhere.Add("one") == Result::NOT_SAVED && nowhere.Match("one"));
	std::filesystem::remove(path);
}

static void TestLines()
{
	std::vector<std::string> output;
	std::vector<std::string> asked;
	Lines lines([&](const std::string& line, bool complete) {
		asked.push_back(line + (complete ? "" : "..."));
		return Verdict{ line.find("bad") != std::string::npos, line.find("light") != std::string::npos, line == "b" ? "a\n" : "" };
	}, [&](const std::string& text, bool highlight) { output.push_back((highlight ? "!" : "") + text); });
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

	lines.Print("one\nlight\ntwo\nb\nbad light\n");
	check({ "one\n", "!light\n", "two\na\nb\n" });
	asked.clear();
	lines.Print("light");
	lines.Flush();
	lines.Print("er\n");
	check({ "!light", "er\n" });
	CHECK(asked.size() == 1 && asked[0] == "light...");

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

static void TestRepeats()
{
	Repeats repeats;
	std::string before;
	CHECK(!repeats.Add("a", 10, before) && before.empty());
	CHECK(repeats.Add("a", 10.1, before) && repeats.Add("a", 10.5, before));
	CHECK(repeats.Check(10.6).empty());
	CHECK(!repeats.Add("b", 10.6, before) && before == "(x3)\n");
	CHECK(repeats.Add("b", 10.6, before));
	CHECK(repeats.Check(11.2) == "b\n" && repeats.Check(12).empty());
	// After a pause.
	CHECK(!repeats.Add("b", 13, before) && before.empty());
	CHECK(!repeats.Add("b", 14, before) && before.empty());
	CHECK(!repeats.Add("", 14, before) && !repeats.Add("", 14, before) && !repeats.Add(" ", 14, before) && !repeats.Add(" ", 14, before));
	CHECK(repeats.Finish().empty());
}

static void TestRecord(const std::filesystem::path& folder)
{
	std::filesystem::remove_all(folder);
	const auto now = Now();
	CHECK(now.date.size() == 10 && now.time.size() == 12 && now.time[8] == '.');
	{
		Record record(folder);
		record.Print("\x02one\ntw");
		record.Print("o\n]rcon_password x\n");
		CHECK(record.Lines().size() == 2 && record.Lines()[0].text == "one" && record.Lines()[1].text == "two");
		CHECK(record.Find("O").size() == 2 && record.Find("w").size() == 1 && !std::filesystem::exists(folder));
		const auto path = record.Save();
		CHECK(Read(path) == '[' + record.Lines()[0].moment.time + "] one\n[" + record.Lines()[1].moment.time + "] two\n");

		record.SetLogging(true);
		record.Print("three\nfour");
		CHECK(record.Update());
		const auto log = Read(folder / (record.Lines()[2].moment.date + ".txt"));
		CHECK(log == '[' + record.Lines()[2].moment.time + "] three\n");
		record.SetLogging(false);
		record.Print("\n");
		CHECK(record.Lines().size() == 4 && Read(folder / (record.Lines()[2].moment.date + ".txt")) == log);
		for (size_t i = 0; i < Record::MAX_LINES; ++i)
			record.Print("x\n");
		CHECK(record.Lines().size() == Record::MAX_LINES && record.Lines()[0].text == "x");
	}
	std::filesystem::remove_all(folder);
	std::ofstream(folder) << "a file where the folder should be";
	Record record(folder);
	record.SetLogging(true);
	record.Print("one\ntwo\n");
	CHECK(!record.Update() && record.Update() && record.Save().empty());
	std::filesystem::remove(folder);
}

static void TestTyped(const std::filesystem::path& path)
{
	std::filesystem::remove(path);
	{
		TypedCommands typed(path);
		for (const auto text : { "one", "\n", "two \n", "", "rcon_password x", "sv_password x", "bxt_console_history_run 1", "one\n" })
			typed.Add(text);
		CHECK((typed.All() == std::vector<std::string>{ "two", "one" }) && Read(path) == "two\none\n");
	}
	TypedCommands typed(path);
	CHECK(typed.All().size() == 2);
	for (size_t i = 0; i < TypedCommands::MAX_COMMANDS; ++i)
		typed.Add(std::to_string(i));
	CHECK(typed.All().size() == TypedCommands::MAX_COMMANDS && typed.All()[0] == "0");
	std::filesystem::remove(path);
}

static void TestEarlierLines(const std::filesystem::path& folder)
{
	const auto add = [&](std::vector<std::string> existing, std::vector<std::string> earlier) {
		Record record(folder);
		for (const auto& line : existing)
			record.AddLine(line);
		record.AddEarlier(earlier);
		std::vector<std::string> result;
		for (const auto& line : record.Lines()) {
			CHECK(line.moment.time.empty() == (result.size() < record.Lines().size() - existing.size()));
			result.push_back(line.text);
		}
		return result;
	};
	using Texts = std::vector<std::string>;
	CHECK((add({}, { "a", "b" }) == Texts{ "a", "b" }));
	CHECK((add({ "c", "d" }, { "a", "b" }) == Texts{ "a", "b", "c", "d" }));
	CHECK((add({ "c", "d" }, { "a", "c", "b", "c", "d" }) == Texts{ "a", "c", "b", "c", "d" }));
	// The file was written before the last line.
	CHECK((add({ "c", "d", "e" }, { "a", "c", "d" }) == Texts{ "a", "c", "d", "e" }));
	CHECK((add({ "c", "d" }, { "a", "c", "x" }) == Texts{ "a", "c", "d" }));

	std::filesystem::remove_all(folder);
	std::filesystem::create_directories(folder);
	std::ofstream(folder / "condump000.txt") << "of the player";
	EarlierLines lines;
	lines.Start({ folder, folder / "missing" });
	std::vector<std::string> read;
	CHECK(!lines.Read(read) && read.empty());
	std::ofstream(folder / "condump1.log") << "something else";
	std::ofstream(folder / "condump001.txt", std::ios::binary) << "one\r\n\r\ntwo\n";
	CHECK(lines.Read(read) && (read == Texts{ "one", "", "two" }));
	CHECK(!std::filesystem::exists(folder / "condump001.txt") && std::filesystem::exists(folder / "condump000.txt"));
	std::filesystem::remove_all(folder);
}

static void TestWindow()
{
	Record record("");
	Window window(record);
	const std::vector<std::string> typed{ "old", "new" };
	const auto press = [&](Key key) { return window.Press(key, typed); };
	CHECK(!window.IsOpen());
	window.Open();
	CHECK(window.IsOpen());

	window.Type("mp\x16");
	press(Key::LEFT);
	window.Type("a");
	CHECK(window.Input() == "map" && window.Caret() == 2);
	press(Key::DELETE_NEXT);
	press(Key::DELETE_NEXT);
	press(Key::BACKSPACE);
	CHECK(window.Input() == "m" && window.Caret() == 1);
	press(Key::HOME);
	press(Key::BACKSPACE);
	press(Key::LEFT);
	CHECK(window.Caret() == 0);
	press(Key::END);
	press(Key::RIGHT);
	CHECK(window.Caret() == 1);

	press(Key::OLDER);
	CHECK(window.Input() == "new" && window.Caret() == 3);
	press(Key::OLDER);
	press(Key::OLDER);
	CHECK(window.Input() == "old");
	press(Key::NEWER);
	press(Key::NEWER);
	press(Key::NEWER);
	CHECK(window.Input() == "m");
	window.Type("ap c1a0\nquit");
	CHECK(press(Key::ENTER) == "map c1a0" && window.Input().empty());
	window.Type("  ");
	CHECK(press(Key::ENTER).empty());
	window.Type(std::string(1000, 'a'));
	CHECK(window.Input().size() == Window::MAX_INPUT);
	press(Key::ENTER);

	CHECK(window.Rows(10, 3).empty());
	for (const auto line : { "1", "] map", "Unknown command: x", "", "abcdefghijKLM" })
		record.AddLine(line);
	auto rows = window.Rows(10, 3);
	CHECK(rows.size() == 3 && rows[0].text.empty() && rows[1].text == "abcdefghij" && rows[2].text == "KLM");
	CHECK(rows[1].time.size() == 8 && rows[2].time.empty());
	window.Scroll(100);
	rows = window.Rows(10, 3);
	CHECK(rows[0].text == "1" && rows[1].kind == LineKind::TYPED && rows[2].kind == LineKind::PROBLEM && rows[2].text == "Unknown co");
	press(Key::PAGE_DOWN);
	CHECK(window.Rows(10, 3)[0].text == "Unknown co");
	window.Scroll(-100);
	CHECK(window.Rows(10, 3)[2].text == "KLM" && window.Rows(100, 100).size() == 5);
	press(Key::CLOSE);
	CHECK(!window.IsOpen());
}

// The game: what it shows, and what the plugin has asked for.
static std::string shown, shown_developer;
static float developer_value = 0;
static std::map<std::string, std::string> cvars;
static std::map<std::string, std::pair<bxt_command_fn, void*>> commands;
static std::map<int, bxt_event_fn> events;
static cl_enginefunc_t functions;
static bool client_loaded = false, client_cmd_fails = false;
static bool bxt_uses_same_function = true;
using PrintFunction = void (__cdecl*)(char*, ...);
static PrintFunction printf_detour, dprintf_detour;
static void (__cdecl* add_text)(const char*);
static std::string queue, ran;
static void (__cdecl* key_event)(int, int);
static void (__cdecl* console_print)(const char*);
static void (__cdecl* console_dprint)(const char*);
static bool console_visible = false;
static cvar_t second_cvar{ const_cast<char*>("Sv_gravity"), const_cast<char*>("800") };
static cvar_t first_cvar{ const_cast<char*>("sv_cheats"), const_cast<char*>("0"), 0, 0, &second_cvar };
static cvar_t* cvar_list = &first_cvar;

#define FORMAT(text) \
	char text[4096]; \
	va_list arguments; \
	va_start(arguments, format); \
	vsnprintf(text, sizeof(text), format, arguments); \
	va_end(arguments)

static void __cdecl NewConsolePrint(const char* text) { shown += text; }
static void __cdecl NewConsoleDPrint(const char* text) { shown += '!' + std::string(text); }

static void __cdecl EnginePrintf(char* format, ...)
{
	FORMAT(text);
	if (new_console)
		console_print(text);
	else
		shown += text;
}

// The older one can use the other function.
static void __cdecl EngineDPrintf(char* format, ...)
{
	FORMAT(text);
	if (!developer_value)
		return;
	shown_developer += text;
	if (new_console)
		console_dprint(text);
	else
		(printf_detour ? printf_detour : EnginePrintf)(const_cast<char*>("%s"), text);
}

static int BXT_CALL FakeHook(bxt_plugin*, void* target, void* detour, void** original)
{
	*original = target;
	if (target == reinterpret_cast<void*>(functions.pfnClientCmd) && client_cmd_fails)
		return 0;
	if (target == reinterpret_cast<void*>(&EnginePrintf))
		printf_detour = reinterpret_cast<PrintFunction>(detour);
	else if (target == reinterpret_cast<void*>(&EngineDPrintf))
		dprintf_detour = reinterpret_cast<PrintFunction>(detour);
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
	api.command = [](bxt_plugin*, const char* name, bxt_command_fn function, void* user) { commands[name] = { function, user }; return 1; };
	api.cvar = [](bxt_plugin*, const char* name, const char* value) {
		return reinterpret_cast<bxt_cvar*>(&cvars.emplace(name, value).first->second);
	};
	api.cvar_float = [](bxt_plugin*, bxt_cvar* cvar) { return std::stof(*reinterpret_cast<std::string*>(cvar)); };
	api.get_interface = [](bxt_plugin*, const char* name) -> void* {
		if (std::string(name) == "engine:cvar_vars")
			return &cvar_list;
		return client_loaded && std::string(name) == "cl_enginefuncs" ? &functions : nullptr;
	};
	api.hook = FakeHook;
	api.hook_bxt = [](bxt_plugin*, const char* name, void* detour, void** next) {
		const std::string function = name;
		if (function == "engine:Cbuf_AddText") {
			add_text = reinterpret_cast<void (__cdecl*)(const char*)>(detour);
			*next = reinterpret_cast<void*>(+[](const char* text) { queue += text; });
		} else if (function == "engine:Key_Event") {
			key_event = reinterpret_cast<void (__cdecl*)(int, int)>(detour);
			// The older console.
			*next = reinterpret_cast<void*>(+[](int, int) { add_text("map c1a0"); add_text("\n"); });
		} else {
			const bool normal = function == "engine:VGuiWrap2_ConPrintf";
			CHECK(normal || function == "engine:VGuiWrap2_ConDPrintf");
			(normal ? console_print : console_dprint) = reinterpret_cast<void (__cdecl*)(const char*)>(detour);
			*next = reinterpret_cast<void*>(normal ? &NewConsolePrint : &NewConsoleDPrint);
		}
		return 1;
	};
	api.game_function = [](bxt_plugin*, const char* name) -> void* {
		if (!new_console)
			return nullptr;
		return reinterpret_cast<void*>(std::string(name) == "engine:VGuiWrap2_ConDPrintf" ? &NewConsoleDPrint : &NewConsolePrint);
	};
	api.build_number = [](bxt_plugin*) { return 6153; };
	api.run = [](bxt_plugin*, const char* text) { ran = text; };
	return api;
}

static std::string Run(const std::string& name, const std::vector<const char*>& arguments = {})
{
	shown.clear();
	const auto& command = commands.at(name);
	command.first(nullptr, static_cast<int>(arguments.size()), arguments.data(), command.second);
	return shown;
}

static PrintFunction Printf()
{
	return new_console ? EnginePrintf : printf_detour;
}

static PrintFunction DPrintf()
{
	return new_console ? EngineDPrintf : dprintf_detour;
}

static std::string Game(const char* text)
{
	shown.clear();
	Printf()(const_cast<char*>("%s"), text);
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

template<typename T>
static void TestFeatures(T frame)
{
	// Many times the same line.
	cvars["bxt_console_combine"] = "1";
	CHECK(Game("same\n") == "same\n" && Game("same\n").empty() && Game("same\n").empty());
	CHECK(Game("other\n") == "(x3)\nother\n");
	Game("same\nsame\nsame\n");
	CHECK(shown == "same\n");
	frame();
	CHECK(shown == "same\n");
	std::this_thread::sleep_for(std::chrono::milliseconds(550));
	frame();
	CHECK(shown == "same\n(x3)\n");
	Game("same\nsame\nsame\n");
	CHECK(Run("bxt_console_highlight_list").compare(0, 5, "(x3)\n") == 0);
	cvars["bxt_console_combine"] = "0";

	CHECK(Run("bxt_console_highlight_add", { "error" }) == "Highlighting lines with \"error\".\n");
	CHECK(Game("an Error\nfine\n") == (new_console ? "!an Error\nfine\n" : ">> an Error\nfine\n"));
	CHECK(Run("bxt_console_highlight_list") == "1. \"error\", highlighted 1 time\n");
	CHECK(Run("bxt_console_highlight_clear") == "Removed every highlight.\n");

	// Only some lines.
	CHECK(Run("bxt_console_only", { "abc" }).find("Showing only") == 0);
	CHECK(Game("xabcx\nhidden line\n") == "xabcx\n");
	cvars["bxt_console_filter"] = "0";
	CHECK(Game("shown\n") == "shown\n");
	cvars["bxt_console_filter"] = "1";
	CHECK(Run("bxt_console_only") == "Everything is shown again.\n" && Game("shown\n") == "shown\n");

	// Searching finds hidden lines, but not the plugin's own messages.
	const auto found = Run("bxt_console_find", { "hidden line" });
	CHECK(found.compare(0, 27, "1 line has \"hidden line\":\n[") == 0 && found.find("] hidden line\n") != std::string::npos);
	CHECK(Run("bxt_console_find", { "Showing only" }) == "0 lines have \"Showing only\".\n");
	const auto many = Run("bxt_console_find", { "Cbuf_AddText: overflow" });
	CHECK(many.find("the last 50:") != std::string::npos && std::count(many.begin(), many.end(), '\n') == 51);

	CHECK(Run("bxt_console_commands", { "SV_" }) == "Found 3 with \"SV_\":\nsv_cheats = \"0\"\nSv_gravity = \"800\"\nsv_restart\n");
	CHECK(Run("bxt_console_commands", { "xyz" }) == "Found 0 with \"xyz\".\n");
	CHECK(Run("bxt_console_commands").find("Usage") == 0);

	// Only what is typed in the console is remembered.
	add_text("not typed");
	key_event(K_ENTER, 1);
	CHECK(Run("bxt_console_history") == "No commands found.\n");
	console_visible = true;
	key_event('a', 1);
	key_event(K_ENTER, 0);
	CHECK(Run("bxt_console_history") == "No commands found.\n");
	key_event(K_ENTER, 1);
	console_visible = false;
	CHECK(Run("bxt_console_history", { "MAP" }).compare(0, 12, "1. map c1a0\n") == 0);
	CHECK(Run("bxt_console_history_run", { "2" }).find("Usage") == 0 && ran.empty());
	CHECK(Run("bxt_console_history_run", { "1" }) == "] map c1a0\n" && ran == "map c1a0");
}

static void TestPlugin()
{
	static const auto api = MakeApi();
	functions.Con_Printf = EnginePrintf;
	functions.Con_DPrintf = EngineDPrintf;
	functions.Con_IsVisible = [] { return console_visible ? 1 : 0; };
	functions.pfnClientCmd = [](char*) { return 0; };
	static const char* const names[] = { "map", "sv_restart", nullptr };
	functions.pfnGetFirstCmdFunctionHandle = [] { return (void*)&names[0]; };
	functions.pfnGetNextCmdFunctionHandle = [](void* handle) {
		const auto next = static_cast<const char* const*>(handle) + 1;
		return *next ? (void*)next : nullptr;
	};
	functions.pfnGetCmdFunctionName = [](void* handle) { return *static_cast<const char* const*>(handle); };
	functions.pfnGetCvarFloat = [](char*) { return developer_value; };

	bxt_api old = api;
	old.version = 2;
	CHECK(!bxt_plugin_main(&old, nullptr));
	CHECK(bxt_plugin_main(&api, nullptr));
	CHECK(!printf_detour && commands.size() == 16);
	TestQueue();
	client_loaded = true;
	client_cmd_fails = new_console;
	shown.clear();
	const auto frame = [] { events[BXT_EVENT_FRAME](nullptr, nullptr, nullptr); };
	frame();
	CHECK((shown.find("may not be remembered") != std::string::npos) == client_cmd_fails);
	CHECK(!printf_detour == new_console && !dprintf_detour == new_console);

	// Without filters nothing changes.
	cvars["bxt_console_combine"] = "0";
	CHECK(Run("bxt_console_filter_list").find("no filters") != std::string::npos);
	CHECK(Game("Cbuf_AddText: overflow\n") == "Cbuf_AddText: overflow\n");
	CHECK(Game("100%d %s\n") == "100%d %s\n");
	CHECK(Game("part") == "part");
	shown.clear();
	Printf()(const_cast<char*>("%d %.2f %s\n"), 5, 1.5, "x");
	CHECK(shown == "5 1.50 x\n");

	CHECK(Run("bxt_console_filter_add").find("Usage") != std::string::npos);
	CHECK(Run("bxt_console_filter_add", { "Cbuf_AddText", ":", "overflow" }).find("Usage") != std::string::npos);
	CHECK(Run("bxt_console_filter_add", { "Cbuf_AddText: overflow" }) == "Hiding lines with \"Cbuf_AddText: overflow\".\n");
	CHECK(Run("bxt_console_filter_add", { "cbuf_addtext: overflow" }).find("already") != std::string::npos);
	CHECK(Run("bxt_console_filter_add", { "*" }).find("needs some text") != std::string::npos);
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
	DPrintf()(const_cast<char*>("%s"), "Cbuf_AddText: overflow\n");
	CHECK(shown_developer.empty() && Run("bxt_console_filter_list").find("339") != std::string::npos);
	developer_value = 1;
	Game("first ");
	DPrintf()(const_cast<char*>("%s"), "Cbuf_AddText: overflow\n");
	DPrintf()(const_cast<char*>("second %d\n"), 2);
	CHECK(shown == (new_console ? "first !second 2\n" : "first second 2\n") && (new_console || shown_developer == "second 2\n"));
	Game("\n");
	CHECK(Run("bxt_console_filter_list").find("340") != std::string::npos);

	// Other threads don't touch the filters.
	shown.clear();
	std::thread([] { Printf()(const_cast<char*>("Cbuf_AddText: overflow\n")); }).join();
	CHECK(shown == "Cbuf_AddText: overflow\n");

	cvars["bxt_console_filter"] = "0";
	CHECK(Game("Cbuf_AddText: overflow\n") == "Cbuf_AddText: overflow\n");
	CHECK(Run("bxt_console_filter_list").find("Filtering is off") != std::string::npos);
	cvars["bxt_console_filter"] = "1";

	// If the older engine prints with another function than the client library.
	bxt_uses_same_function = false;
	CHECK((Run("bxt_console_filter_list").find("report this with the number 6153") == std::string::npos) == new_console);
	bxt_uses_same_function = true;

	CHECK(Run("bxt_console_filter_remove", { "2" }).find("no filter") != std::string::npos);
	CHECK(Run("bxt_console_filter_remove", { "1" }).find("Removed the filter for \"Cbuf") == 0);
	CHECK(Game("Cbuf_AddText: overflow\n") == "Cbuf_AddText: overflow\n");
	Run("bxt_console_filter_add", { "one" });
	CHECK(Run("bxt_console_filter_clear") == "Removed every filter.\n" && Game("one\n") == "one\n");

	TestFeatures(frame);

	Run("bxt_console_filter_add", { "one" });
	Game("wait");
	events[BXT_EVENT_UNLOAD](nullptr, nullptr, nullptr);
	CHECK(shown == "wait" && Game("one\n") == "one\n");
	Run("bxt_console_filter_clear");
}

int main(int argc, char** argv)
{
	new_console = argc > 1 && std::string(argv[1]) == "new";
	// The plugin's file from the last time, which is next to the tests.
	std::filesystem::remove(std::filesystem::path(argv[0]).parent_path() / "history.txt");
	TestMatches();
	TestFilters(std::filesystem::temp_directory_path() / "bxt-console-tests-filters.txt");
	TestLines();
	TestRepeats();
	TestEarlierLines(std::filesystem::temp_directory_path() / "bxt-console-tests-earlier");
	TestWindow();
	TestRecord(std::filesystem::temp_directory_path() / "bxt-console-tests-logs");
	TestTyped(std::filesystem::temp_directory_path() / "bxt-console-tests-history.txt");
	TestPlugin();
	std::cout << checks - failures << " of " << checks << " checks passed\n";
	return failures != 0;
}
