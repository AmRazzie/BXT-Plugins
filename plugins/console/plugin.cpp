// Hides lines in the console, and keeps Bunnymod XT's data in demos out of the command queue.
//
// Everything that the game, Bunnymod XT and the plugins print goes through Con_Printf(), or Con_DPrintf() for the
// messages of "developer 1". This plugin is in front of both.

#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <memory>
#include <string>
#include <thread>

#include <bxt_plugin.h>
#include <hlsdk.hpp>

#ifndef _WIN32
#include <dlfcn.h>
#endif

#include "filters.hpp"
#include "lines.hpp"

using namespace console;

namespace
{
	using PrintFunction = void (__cdecl*)(char* format, ...);

	const bxt_api* api;
	bxt_plugin* plugin;
	bxt_cvar* enabled;
	std::thread::id main_thread;

	std::unique_ptr<Filters> filters;
	std::unique_ptr<Lines> normal, developer;

	float (*GetCvarFloat)(char* name);
	bool hooks_tried;
	PrintFunction next_Con_Printf, next_Con_DPrintf;
	void (__cdecl* next_Cbuf_AddText)(const char* text);

	// Text that is already filtered, or that this plugin prints itself.
	bool pass;
	// Whether what Bunnymod XT prints comes here. If it doesn't, the engine's own messages don't either.
	bool seen;

	struct Passing
	{
		const bool before = pass;
		Passing() { pass = true; }
		~Passing() { pass = before; }
	};

	void CallNext(PrintFunction next, const std::string& text)
	{
		Passing passing;
		next(const_cast<char*>("%s"), text.c_str());
	}

	bool Filtering()
	{
		return !filters->All().empty() && api->cvar_float(plugin, enabled) != 0;
	}

	void Print(PrintFunction next, Lines& lines, Lines& others, const char* text)
	{
		if (std::this_thread::get_id() != main_thread || pass) {
			seen = true;
			next(const_cast<char*>("%s"), text);
			return;
		}

		others.Flush();
		if (Filtering()) {
			lines.Print(text);
		} else {
			lines.Flush();
			CallNext(next, text);
		}
	}

	// As long as the engine's own buffer.
	#define FORMAT(text, format) \
		char text[4096]; \
		va_list arguments; \
		va_start(arguments, format); \
		vsnprintf(text, sizeof(text), format, arguments); \
		va_end(arguments)

	void __cdecl Con_Printf(char* format, ...)
	{
		FORMAT(text, format);
		Print(next_Con_Printf, *normal, *developer, text);
	}

	void __cdecl Con_DPrintf(char* format, ...)
	{
		FORMAT(text, format);
		// The game doesn't show these without "developer 1", so there's nothing to hide.
		if (std::this_thread::get_id() == main_thread && !pass && GetCvarFloat(const_cast<char*>("developer")) == 0) {
			CallNext(next_Con_DPrintf, text);
			return;
		}
		Print(next_Con_DPrintf, *developer, *normal, text);
	}

	// Bunnymod XT saves its data in demos as comments. The game puts hundreds of them into its command queue at once when
	// a demo starts. They don't fit, so it prints "Cbuf_AddText: overflow" for each, and real commands can get lost too.
	// Bunnymod XT has already read them from the demo before this, and as commands they do nothing.
	void __cdecl Cbuf_AddText(const char* text)
	{
		constexpr char DEMO_DATA[] = "//BXTD0";
		if (text && std::strncmp(text, DEMO_DATA, sizeof(DEMO_DATA) - 1) == 0) {
			// The comment ends with its line.
			text = std::strchr(text, '\n');
			if (!text)
				return;
		}
		next_Cbuf_AddText(text);
	}

	void Flush()
	{
		normal->Flush();
		developer->Flush();
	}

	// For the plugin's own messages, which are never hidden.
	void Say(const std::string& text)
	{
		Flush();
		Passing passing;
		api->print(plugin, text.c_str());
	}

	bool Hook(PrintFunction target, PrintFunction detour, PrintFunction* next)
	{
		return target && api->hook(plugin, reinterpret_cast<void*>(target), reinterpret_cast<void*>(detour),
			reinterpret_cast<void**>(next));
	}

	void HookEngine()
	{
		if (hooks_tried)
			return;
		// Not there before the game has loaded its client library.
		const auto engine = static_cast<cl_enginefunc_t*>(api->get_interface(plugin, "cl_enginefuncs"));
		if (!engine || !engine->Con_Printf)
			return;
		hooks_tried = true;
		GetCvarFloat = engine->pfnGetCvarFloat;

		if (!Hook(engine->Con_Printf, Con_Printf, &next_Con_Printf))
			Say("Couldn't change how the game prints, so nothing is hidden in the console.\n");
		else if (!Hook(engine->Con_DPrintf, Con_DPrintf, &next_Con_DPrintf))
			Say("The messages of \"developer 1\" can't be hidden in this version of the game.\n");
	}

	std::string Quoted(const std::string& text)
	{
		return '"' + text + '"';
	}

	// Says what was done, and adds the problems that the player should know about.
	void SayResult(std::string text, Filters::Result result)
	{
		if (result == Filters::Result::NOT_SAVED)
			text += "It couldn't be saved to filters.txt, so it's forgotten when the game closes.\n";
		if (api->cvar_float(plugin, enabled) == 0)
			text += "Filtering is off. Use bxt_console_filter 1 to turn it on.\n";
		seen = false;
		Say(text);
		if (next_Con_Printf && !seen)
			Say("The game's own messages can't be hidden in this version of the game. Please report this.\n");
	}

	void BXT_CALL Add(bxt_plugin*, int argc, const char* const* argv, void*)
	{
		if (argc != 1) {
			// The game splits text without quotes also at some punctuation, so it can't be put together again.
			Say("Usage: bxt_console_filter_add \"text\"\n"
				"Hides the lines that have the text. Use * for any text in between. The quotes are needed.\n");
			return;
		}
		const auto result = filters->Add(argv[0]);
		if (result == Filters::Result::INVALID)
			Say("The filter needs some text, or it would hide everything.\n");
		else if (result == Filters::Result::EXISTS)
			Say("There's already a filter for " + Quoted(argv[0]) + ".\n");
		else
			SayResult("Hiding lines with " + Quoted(argv[0]) + ".\n", result);
	}

	void BXT_CALL Remove(bxt_plugin*, int argc, const char* const* argv, void*)
	{
		if (argc != 1) {
			Say("Usage: bxt_console_filter_remove <number or \"text\">\n"
				"The numbers are in bxt_console_filter_list.\n");
			return;
		}
		std::string removed;
		const auto result = filters->Remove(argv[0], removed);
		if (result == Filters::Result::NOT_FOUND)
			Say("There's no filter " + Quoted(argv[0]) + ". See bxt_console_filter_list.\n");
		else
			SayResult("Showing lines with " + Quoted(removed) + " again.\n", result);
	}

	void BXT_CALL Clear(bxt_plugin*, int, const char* const*, void*)
	{
		SayResult("Removed all filters.\n", filters->Clear());
	}

	void BXT_CALL List(bxt_plugin*, int, const char* const*, void*)
	{
		const auto& all = filters->All();
		if (all.empty()) {
			Say("There are no filters. Add one with bxt_console_filter_add \"text\".\n");
			return;
		}
		std::string text;
		for (size_t i = 0; i < all.size(); ++i)
			text += std::to_string(i + 1) + ". " + Quoted(all[i].text) + ", hidden " + std::to_string(all[i].hidden)
				+ (all[i].hidden == 1 ? " time\n" : " times\n");
		SayResult(text, Filters::Result::OK);
	}

	void BXT_CALL Frame(bxt_plugin*, const char*, void*)
	{
		HookEngine();
		Flush();
	}

	void BXT_CALL Unload(bxt_plugin*, const char*, void*)
	{
		Flush();
		// The hooks are removed after this.
		pass = true;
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
}

BXT_PLUGIN_EXPORT int BXT_CALL bxt_plugin_main(const bxt_api* bxt, bxt_plugin* self)
{
	if (bxt->version < 3)
		return 0;

	api = bxt;
	plugin = self;
	main_thread = std::this_thread::get_id();

	const auto hides = [](const std::string& line) { return filters->Hides(line); };
	filters = std::make_unique<Filters>(Folder() / "filters.txt");
	normal = std::make_unique<Lines>(hides, [](const std::string& text) { CallNext(next_Con_Printf, text); });
	developer = std::make_unique<Lines>(hides, [](const std::string& text) { CallNext(next_Con_DPrintf, text); });

	enabled = api->cvar(plugin, "bxt_console_filter", "1");
	if (!enabled
		|| !api->command(plugin, "bxt_console_filter_add", Add, nullptr)
		|| !api->command(plugin, "bxt_console_filter_remove", Remove, nullptr)
		|| !api->command(plugin, "bxt_console_filter_list", List, nullptr)
		|| !api->command(plugin, "bxt_console_filter_clear", Clear, nullptr))
		return 0;

	api->on(plugin, BXT_EVENT_FRAME, Frame, nullptr);
	api->on(plugin, BXT_EVENT_UNLOAD, Unload, nullptr);
	if (!api->hook_bxt(plugin, "engine:Cbuf_AddText", reinterpret_cast<void*>(Cbuf_AddText),
		reinterpret_cast<void**>(&next_Cbuf_AddText)))
		Say("Couldn't change the command queue, so demos can still print \"Cbuf_AddText: overflow\".\n");
	HookEngine();
	return 1;
}
