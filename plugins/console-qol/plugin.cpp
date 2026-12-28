// The commands and variables of Console QoL.

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <iterator>
#include <string>
#include <vector>

#include <hlsdk.hpp>
#include "HLSDK/common/cvardef.h"

#ifndef _WIN32
#include <dlfcn.h>
#endif

#include "earlier.hpp"
#include "screen.hpp"
#include "shared.hpp"

namespace console
{
	const bxt_api* api;
	bxt_plugin* plugin;
	Settings settings;
	std::unique_ptr<Filters> filters, highlights;
	std::unique_ptr<Record> record, shown;
	std::unique_ptr<Window> window;
	std::unique_ptr<TypedCommands> typed;
	std::string only;
	bool waiting_for_earlier;

	void RunTyped(const std::string& command)
	{
		typed->Add(command);
		if (!IsPrivate(command))
			record->AddLine("] " + command);
		Say("] " + command + '\n');
		api->run(plugin, command.c_str());
	}
}

using namespace console;

namespace
{
	constexpr size_t MAX_SHOWN = 50, MAX_COMMANDS_SHOWN = 200;

	// The game splits text without quotes also at some punctuation, so it can't be put together again.
	const char* const ABOUT_TEXT = "Use * for any text in between. The quotes are needed.\n";

	std::string Quoted(const std::string& text)
	{
		return '"' + text + '"';
	}

	std::string Count(size_t count, const char* one, const char* many)
	{
		return std::to_string(count) + ' ' + (count == 1 ? one : many);
	}

	// Filters and highlights have the same commands.
	struct List
	{
		std::unique_ptr<Filters>& entries;
		std::string command, file;
		const char* does;
		const char* doing;
		const char* done;
		const char* name;
	};

	List lists[] = {
		{ filters, "bxt_console_filter", "filters.txt", "Hides", "Hiding", "hidden", "filter" },
		{ highlights, "bxt_console_highlight", "highlights.txt", "Highlights", "Highlighting", "highlighted", "highlight" },
	};

	// Also says the problems that the player should know about.
	void SayResult(const List& list, std::string text, Filters::Result result)
	{
		if (result == Filters::Result::NOT_SAVED)
			text += "It couldn't be saved to " + list.file + ", so it's forgotten when the game closes.\n";
		if (&list.entries == &filters && !IsOn(settings.filter))
			text += "Filtering is off. Use bxt_console_filter 1 to turn it on.\n";
		Say(text);
		if (!OutputWorks())
			Say("The game's own messages can't be changed in this version of the game. Please report this with the number "
				+ std::to_string(api->build_number(plugin)) + ".\n");
	}

	void BXT_CALL Add(bxt_plugin*, int argc, const char* const* argv, void* user)
	{
		const auto& list = *static_cast<const List*>(user);
		if (argc != 1) {
			Say("Usage: " + list.command + "_add \"text\"\n" + list.does + " the lines that have the text. " + ABOUT_TEXT);
			return;
		}
		const auto result = list.entries->Add(argv[0]);
		if (result == Filters::Result::INVALID)
			Say("It needs some text, or it would be for every line.\n");
		else if (result == Filters::Result::EXISTS)
			Say(std::string("There's already a ") + list.name + " for " + Quoted(argv[0]) + ".\n");
		else
			SayResult(list, std::string(list.doing) + " lines with " + Quoted(argv[0]) + ".\n", result);
	}

	void BXT_CALL Remove(bxt_plugin*, int argc, const char* const* argv, void* user)
	{
		const auto& list = *static_cast<const List*>(user);
		if (argc != 1) {
			Say("Usage: " + list.command + "_remove <number or \"text\">\nThe numbers are in " + list.command + "_list.\n");
			return;
		}
		std::string removed;
		const auto result = list.entries->Remove(argv[0], removed);
		if (result == Filters::Result::NOT_FOUND)
			Say(std::string("There's no ") + list.name + ' ' + Quoted(argv[0]) + ". See " + list.command + "_list.\n");
		else
			SayResult(list, std::string("Removed the ") + list.name + " for " + Quoted(removed) + ".\n", result);
	}

	void BXT_CALL Clear(bxt_plugin*, int, const char* const*, void* user)
	{
		const auto& list = *static_cast<const List*>(user);
		SayResult(list, std::string("Removed every ") + list.name + ".\n", list.entries->Clear());
	}

	void BXT_CALL Show(bxt_plugin*, int, const char* const*, void* user)
	{
		const auto& list = *static_cast<const List*>(user);
		const auto& all = list.entries->All();
		if (all.empty()) {
			Say(std::string("There are no ") + list.name + "s. Add one with " + list.command + "_add \"text\".\n");
			return;
		}
		std::string text;
		for (size_t i = 0; i < all.size(); ++i)
			text += std::to_string(i + 1) + ". " + Quoted(all[i].text) + ", " + list.done + ' '
				+ Count(all[i].count, "time", "times") + '\n';
		SayResult(list, text, Filters::Result::OK);
	}

	void BXT_CALL Only(bxt_plugin*, int argc, const char* const* argv, void*)
	{
		if (argc > 1) {
			Say(std::string("Usage: bxt_console_only \"text\"\nShows only the lines that have the text. ") + ABOUT_TEXT
				+ "Without a text everything is shown again.\n");
			return;
		}
		const std::string text = argc ? argv[0] : "";
		if (text.empty()) {
			Say(only.empty() ? "Everything is shown. Use bxt_console_only \"text\" to show only the lines with a text.\n"
				: "Everything is shown again.\n");
			only.clear();
			return;
		}
		Say("Showing only lines with " + Quoted(text) + ". Use bxt_console_only without a text to show everything again.\n"
			+ (IsOn(settings.filter) ? "" : "Filtering is off. Use bxt_console_filter 1 to turn it on.\n"));
		only = text;
	}

	void BXT_CALL Find(bxt_plugin*, int argc, const char* const* argv, void*)
	{
		if (argc != 1) {
			Say(std::string("Usage: bxt_console_find \"text\"\nFinds the text in what was printed earlier, also in hidden lines. ")
				+ ABOUT_TEXT);
			return;
		}
		const auto found = record->Find(argv[0]);
		std::string text = Count(found.size(), "line has ", "lines have ") + Quoted(argv[0]);
		text += found.size() > MAX_SHOWN ? ". These are the last " + std::to_string(MAX_SHOWN) + ":\n" : found.empty() ? ".\n" : ":\n";
		for (size_t i = found.size() > MAX_SHOWN ? found.size() - MAX_SHOWN : 0; i < found.size(); ++i)
			text += (found[i]->moment.time.empty() ? "" : '[' + found[i]->moment.time.substr(0, 8) + "] ") + found[i]->text + '\n';
		Say(text);
	}

	void BXT_CALL FindCommands(bxt_plugin*, int argc, const char* const* argv, void*)
	{
		if (argc != 1) {
			Say(std::string("Usage: bxt_console_commands \"text\"\nFinds commands and variables with the text in their name. ")
				+ ABOUT_TEXT);
			return;
		}
		const std::string text = argv[0];
		std::vector<std::string> found;

		const auto variables = static_cast<cvar_t**>(api->get_interface(plugin, "engine:cvar_vars"));
		for (auto cvar = variables ? *variables : nullptr; cvar; cvar = cvar->next)
			if (cvar->name && Matches(cvar->name, text))
				found.push_back(std::string(cvar->name) + " = " + Quoted(cvar->string ? cvar->string : ""));

		const auto engine = static_cast<cl_enginefunc_t*>(api->get_interface(plugin, "cl_enginefuncs"));
		if (engine && engine->pfnGetFirstCmdFunctionHandle) {
			for (auto command = engine->pfnGetFirstCmdFunctionHandle(); command; command = engine->pfnGetNextCmdFunctionHandle(command)) {
				const auto name = engine->pfnGetCmdFunctionName(command);
				if (name && Matches(name, text))
					found.push_back(name);
			}
		}

		std::sort(found.begin(), found.end(), [](const std::string& a, const std::string& b) {
			return std::lexicographical_compare(a.begin(), a.end(), b.begin(), b.end(), [](unsigned char x, unsigned char y) {
				return std::tolower(x) < std::tolower(y);
			});
		});
		std::string result = "Found " + std::to_string(found.size()) + " with " + Quoted(text) + (found.empty() ? ".\n"
			: found.size() > MAX_COMMANDS_SHOWN ? ". These are the first " + std::to_string(MAX_COMMANDS_SHOWN) + ":\n" : ":\n");
		for (size_t i = 0; i < std::min(found.size(), MAX_COMMANDS_SHOWN); ++i)
			result += found[i] + '\n';
		Say(result);
	}

	void BXT_CALL Save(bxt_plugin*, int, const char* const*, void*)
	{
		const auto path = record->Save();
		Say(path.empty() ? "The file couldn't be written.\n"
			: "Saved " + Count(record->Lines().size(), "line", "lines") + " to logs/" + path.filename().string()
				+ " in the folder of the plugin.\n");
	}

	void BXT_CALL History(bxt_plugin*, int argc, const char* const* argv, void*)
	{
		if (argc > 1) {
			Say(std::string("Usage: bxt_console_history [\"text\"]\nShows the commands you typed, or those with the text. ") + ABOUT_TEXT);
			return;
		}
		const auto& commands = typed->All();
		std::vector<std::string> found;
		for (size_t i = 0; i < commands.size(); ++i)
			if (!argc || Matches(commands[i], argv[0]))
				found.push_back(std::to_string(i + 1) + ". " + commands[i] + '\n');
		if (found.empty()) {
			Say("No commands found.\n");
			return;
		}
		std::string text;
		for (size_t i = found.size() > MAX_SHOWN ? found.size() - MAX_SHOWN : 0; i < found.size(); ++i)
			text += found[i];
		Say(text + "Use bxt_console_history_run <number> to run one again.\n");
	}

	void BXT_CALL RunFromHistory(bxt_plugin*, int argc, const char* const* argv, void*)
	{
		const auto& commands = typed->All();
		const auto number = argc == 1 ? std::strtoul(argv[0], nullptr, 10) : 0;
		if (number < 1 || number > commands.size()) {
			Say("Usage: bxt_console_history_run <number>\nThe numbers are in bxt_console_history.\n");
			return;
		}
		const auto& command = commands[number - 1];
		Say("] " + command + '\n');
		api->run(plugin, command.c_str());
	}

	void BXT_CALL OpenOrClose(bxt_plugin*, int, const char* const*, void*)
	{
		if (!ToggleWindow())
			Say("The plugin's own console only works in the main menu for now, and after bxt_console_window 1.\n");
	}

	void BXT_CALL Status(bxt_plugin*, int, const char* const*, void*)
	{
		PrintScreenStatus();
	}

	double Seconds()
	{
		return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
	}

	EarlierLines earlier;
	bool earlier_tried;
	double earlier_began, earlier_checked;
	double hud_time = -1;

	bool HasCommand(const cl_enginefunc_t& engine, const std::string& wanted)
	{
		for (auto command = engine.pfnGetFirstCmdFunctionHandle(); command; command = engine.pfnGetNextCmdFunctionHandle(command)) {
			const auto name = engine.pfnGetCmdFunctionName(command);
			if (name && wanted == name)
				return true;
		}
		return false;
	}

	void UpdateEarlierLines()
	{
		constexpr double LONGEST = 3, INTERVAL = 0.2;
		const auto now = Seconds();
		if (!earlier_tried) {
			const auto engine = static_cast<cl_enginefunc_t*>(api->get_interface(plugin, "cl_enginefuncs"));
			if (!engine)
				return;
			earlier_tried = true;
			// Not every version may have it.
			if (!HasCommand(*engine, EarlierLines::COMMAND))
				return;
			const auto game = engine->pfnGetGameDirectory ? engine->pfnGetGameDirectory() : nullptr;
			std::vector<std::filesystem::path> folders{ "." };
			if (game && *game)
				folders.push_back(game);
			earlier.Start(folders);
			waiting_for_earlier = true;
			earlier_began = earlier_checked = now;
			api->run(plugin, EarlierLines::COMMAND);
			return;
		}
		if (!waiting_for_earlier || now - earlier_checked < INTERVAL)
			return;
		earlier_checked = now;
		std::vector<std::string> lines;
		if (earlier.Read(lines)) {
			record->AddEarlier(lines);
			shown->AddEarlier(lines);
			waiting_for_earlier = false;
		} else if (now - earlier_began > LONGEST) {
			waiting_for_earlier = false;
		}
	}

	void BXT_CALL Hud(bxt_plugin*, const char*, void*)
	{
		hud_time = Seconds();
	}

	void BXT_CALL Frame(bxt_plugin*, const char*, void*)
	{
		record->SetLogging(IsOn(settings.log));
		UpdateOutput();
		const bool own_console = IsOn(settings.window);
		// The HUD is only drawn while there's a map.
		constexpr double HUD_PAUSE = 0.5;
		UpdateScreen(own_console, hud_time >= 0 && Seconds() - hud_time < HUD_PAUSE);
		if (own_console)
			UpdateEarlierLines();
		if (!record->Update())
			Say("The log couldn't be written to the logs folder of the plugin.\n");
	}

	void BXT_CALL Unload(bxt_plugin*, const char*, void*)
	{
		StopScreen();
		StopOutput();
		record->SetLogging(false);
	}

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
		return std::filesystem::path(info.dli_fname ? info.dli_fname : "").parent_path();
		#endif
	}

	bool AddCommands()
	{
		const auto add = [](const std::string& name, bxt_command_fn function, void* user = nullptr) {
			return api->command(plugin, name.c_str(), function, user) != 0;
		};
		for (auto& list : lists)
			if (!add(list.command + "_add", Add, &list) || !add(list.command + "_remove", Remove, &list)
				|| !add(list.command + "_list", Show, &list) || !add(list.command + "_clear", Clear, &list))
				return false;
		return add("bxt_console_only", Only) && add("bxt_console_find", Find) && add("bxt_console_commands", FindCommands)
			&& add("bxt_console_save", Save) && add("bxt_console_history", History)
			&& add("bxt_console_history_run", RunFromHistory) && add("bxt_console_window_toggle", OpenOrClose)
			&& add("bxt_console_window_status", Status);
	}
}

BXT_PLUGIN_EXPORT int BXT_CALL bxt_plugin_main(const bxt_api* bxt, bxt_plugin* self)
{
	if (bxt->version < 3)
		return 0;

	api = bxt;
	plugin = self;
	const auto folder = Folder();
	filters = std::make_unique<Filters>(folder / lists[0].file);
	highlights = std::make_unique<Filters>(folder / lists[1].file);
	record = std::make_unique<Record>(folder / "logs");
	shown = std::make_unique<Record>(folder / "logs");
	window = std::make_unique<Window>(*shown);
	typed = std::make_unique<TypedCommands>(folder / "history.txt");

	settings.filter = api->cvar(plugin, "bxt_console_filter", "1");
	settings.combine = api->cvar(plugin, "bxt_console_combine", "1");
	settings.log = api->cvar(plugin, "bxt_console_log", "0");
	settings.window = api->cvar(plugin, "bxt_console_window", "0");
	if (!settings.window || !settings.filter || !settings.combine || !settings.log || !AddCommands())
		return 0;

	api->on(plugin, BXT_EVENT_FRAME, Frame, nullptr);
	api->on(plugin, BXT_EVENT_HUD, Hud, nullptr);
	api->on(plugin, BXT_EVENT_UNLOAD, Unload, nullptr);
	StartOutput();
	return 1;
}
