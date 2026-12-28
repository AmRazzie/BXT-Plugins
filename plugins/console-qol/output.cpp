// Changes what the game, Bunnymod XT and the plugins print, and notices the commands that the player types.
//
// In versions with the newer console, all text comes to it through VGuiWrap2_ConPrintf(), or VGuiWrap2_ConDPrintf() for
// the messages of "developer 1". Bunnymod XT already hooks these. If they aren't found, this is in front of Con_Printf()
// and Con_DPrintf() instead.

#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <thread>

#include <hlsdk.hpp>
#include "HLSDK/public/keydefs.h"

#ifdef _MSC_VER
#include <intrin.h>
#define RETURN_ADDRESS() _ReturnAddress()
#else
#define RETURN_ADDRESS() __builtin_return_address(0)
#endif

#include "earlier.hpp"
#include "lines.hpp"
#include "shared.hpp"

namespace console
{
	namespace
	{
		using PrintFunction = void (__cdecl*)(char* format, ...);
		using ConsolePrint = void (__cdecl*)(const char* text);

		std::thread::id main_thread;
		std::unique_ptr<Lines> normal, developer;
		Repeats repeats;

		bool hooks_tried;
		// Whether the lines are changed on their way to the newer console, or in the functions for printing.
		bool newer_console;
		ConsolePrint next_VGuiWrap2_ConPrintf, next_VGuiWrap2_ConDPrintf;
		PrintFunction next_Con_Printf, next_Con_DPrintf;
		void (__cdecl* next_Cbuf_AddText)(const char* text);
		void (__cdecl* next_Key_Event)(int key, int down);
		int (__cdecl* next_ClientCmd)(char* command);
		float (*GetCvarFloat)(char* name);
		int (*ConsoleIsVisible)();

		// Text that is already filtered, or that this plugin prints itself.
		bool pass;
		// Whether what Bunnymod XT prints comes here. If it doesn't, the engine's own messages don't either.
		bool seen = true;
		// While the game handles the Enter key in its older console.
		bool inside_enter;
		double enter_time = -1;

		struct Set
		{
			bool& value;
			const bool before;
			Set(bool& value, bool now) : value(value), before(value) { value = now; }
			~Set() { value = before; }
		};

		double Seconds()
		{
			return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
		}

		bool OnMainThread()
		{
			return std::this_thread::get_id() == main_thread;
		}

		bool Works()
		{
			return newer_console || next_Con_Printf;
		}

		void SendNormal(const std::string& text)
		{
			if (text.empty())
				return;
			Set passing(pass, true);
			if (newer_console)
				next_VGuiWrap2_ConPrintf(text.c_str());
			else
				next_Con_Printf(const_cast<char*>("%s"), text.c_str());
		}

		void SendDeveloper(const std::string& text)
		{
			if (text.empty())
				return;
			Set passing(pass, true);
			if (newer_console)
				next_VGuiWrap2_ConDPrintf(text.c_str());
			else
				next_Con_DPrintf(const_cast<char*>("%s"), text.c_str());
		}

		void ShowNormal(const std::string& text)
		{
			shown->Print(text);
			SendNormal(text);
		}

		void ShowDeveloper(const std::string& text)
		{
			shown->Print(text);
			SendDeveloper(text);
		}

		void PrintNormal(const std::string& text, bool highlight)
		{
			// The newer console has a second color, which the game uses for the messages of "developer 1".
			if (highlight && newer_console)
				ShowDeveloper(text);
			else
				ShowNormal(highlight ? ">> " + text : text);
		}

		void PrintDeveloper(const std::string& text, bool highlight)
		{
			// These already have the other color.
			ShowDeveloper(highlight ? ">> " + text : text);
		}

		Verdict Decide(const std::string& line, bool complete)
		{
			Verdict verdict;
			if (IsOn(settings.filter) && ((!only.empty() && !Matches(line, only)) || filters->Match(line))) {
				verdict.hide = true;
				return verdict;
			}
			if (complete && IsOn(settings.combine))
				verdict.hide = repeats.Add(line, Seconds(), verdict.before);
			else
				verdict.before = repeats.Finish();
			verdict.highlight = !verdict.hide && highlights->Match(line);
			return verdict;
		}

		bool ChangesLines()
		{
			return IsOn(settings.combine) || !highlights->All().empty()
				|| (IsOn(settings.filter) && (!only.empty() || !filters->All().empty()));
		}

		// Returns false if the text should just be printed.
		bool IsForPlugin()
		{
			if (!OnMainThread())
				return false;
			seen = true;
			return !pass;
		}

		void Print(void (*send)(const std::string&), Lines& lines, Lines& others, const char* text)
		{
			if (waiting_for_earlier && Matches(text, EarlierLines::COMMAND))
				return;
			record->Print(text);
			others.Flush();
			if (ChangesLines()) {
				lines.Print(text);
			} else {
				lines.Flush();
				ShowNormal(repeats.Finish());
				send(text);
			}
		}

		void __cdecl VGuiWrap2_ConPrintf(const char* text)
		{
			if (newer_console && text && IsForPlugin())
				Print(ShowNormal, *normal, *developer, text);
			else
				next_VGuiWrap2_ConPrintf(text);
		}

		void __cdecl VGuiWrap2_ConDPrintf(const char* text)
		{
			if (newer_console && text && IsForPlugin())
				Print(ShowDeveloper, *developer, *normal, text);
			else
				next_VGuiWrap2_ConDPrintf(text);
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
			if (IsForPlugin())
				Print(ShowNormal, *normal, *developer, text);
			else
				next_Con_Printf(const_cast<char*>("%s"), text);
		}

		void __cdecl Con_DPrintf(char* format, ...)
		{
			FORMAT(text, format);
			// The game doesn't show these without "developer 1", so there's nothing to change.
			if (IsForPlugin() && GetCvarFloat(const_cast<char*>("developer")) != 0)
				Print(ShowDeveloper, *developer, *normal, text);
			else if (OnMainThread())
				SendDeveloper(text);
			else
				next_Con_DPrintf(const_cast<char*>("%s"), text);
		}

		// Bunnymod XT saves its data in demos as comments. The game puts hundreds of them into its command queue at once
		// when a demo starts. They don't fit, so it prints "Cbuf_AddText: overflow" for each, and real commands can get
		// lost too. Bunnymod XT has already read them from the demo before this, and as commands they do nothing.
		void __cdecl Cbuf_AddText(const char* text)
		{
			constexpr char DEMO_DATA[] = "//BXTD0";
			if (text && std::strncmp(text, DEMO_DATA, sizeof(DEMO_DATA) - 1) == 0) {
				// The comment ends with its line.
				text = std::strchr(text, '\n');
				if (!text)
					return;
			}
			if (inside_enter && text && OnMainThread())
				typed->Add(text);
			next_Cbuf_AddText(text);
		}

		void __cdecl Key_Event(int key, int down)
		{
			// In the game itself the key can have a bind, and that isn't typed.
			const bool enter = down && (key == K_ENTER || key == K_KP_ENTER) && ConsoleIsVisible && ConsoleIsVisible();
			Set inside(inside_enter, enter);
			next_Key_Event(key, down);
		}

		// The newer console is in the library with the game's menus, and it also uses this function for its buttons. So it's
		// only a typed command if Enter was pressed.
		bool IsFromConsole(const void* caller)
		{
			#ifdef _WIN32
			constexpr double LONGEST = 0.5;
			if (GetAsyncKeyState(VK_RETURN) & 0x8000)
				enter_time = Seconds();
			if (enter_time < 0 || Seconds() - enter_time > LONGEST)
				return false;
			HMODULE module = nullptr;
			GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
				static_cast<LPCSTR>(caller), &module);
			return module && module == GetModuleHandleA("GameUI.dll");
			#else
			return false;
			#endif
		}

		int __cdecl ClientCmd(char* command)
		{
			if (command && OnMainThread() && IsFromConsole(RETURN_ADDRESS())) {
				typed->Add(command);
				// This console shows the command without the game's functions for printing.
				const std::string text = command;
				if (text.find_first_not_of(" \r\n") != std::string::npos && !IsPrivate(text)) {
					const auto line = "] " + text.substr(0, text.find_last_not_of(" \r\n") + 1);
					record->AddLine(line);
					shown->AddLine(line);
				}
			}
			return next_ClientCmd(command);
		}

		void Flush()
		{
			normal->Flush();
			developer->Flush();
		}

		// Version 3248 decrypts its engine into memory that isn't marked as code, and functions there can't be hooked.
		void MarkAsExecutable(void* function)
		{
			#ifdef _WIN32
			constexpr DWORD EXECUTABLE = PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
			// More than the start of the function that is changed.
			constexpr SIZE_T SIZE = 32;
			MEMORY_BASIC_INFORMATION info;
			DWORD before;
			if (VirtualQuery(function, &info, sizeof(info)) && !(info.Protect & EXECUTABLE))
				VirtualProtect(function, SIZE, PAGE_EXECUTE_READWRITE, &before);
			#endif
		}

		template<typename T>
		bool Hook(T target, T detour, T* next)
		{
			if (!target)
				return false;
			MarkAsExecutable(reinterpret_cast<void*>(target));
			if (api->hook(plugin, reinterpret_cast<void*>(target), reinterpret_cast<void*>(detour), reinterpret_cast<void**>(next)))
				return true;
			// It can be set even if the function wasn't hooked.
			*next = nullptr;
			return false;
		}

		template<typename T>
		bool HookBXT(const char* name, T detour, T* next)
		{
			return api->hook_bxt(plugin, name, reinterpret_cast<void*>(detour), reinterpret_cast<void**>(next)) != 0;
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
			ConsoleIsVisible = engine->Con_IsVisible;

			if (!Hook<int (__cdecl*)(char*)>(engine->pfnClientCmd, ClientCmd, &next_ClientCmd))
				Say("The commands you type may not be remembered in this version of the game.\n");
			if (newer_console)
				return;
			if (!Hook<PrintFunction>(engine->Con_Printf, Con_Printf, &next_Con_Printf)) {
				Say("Couldn't change how the game prints, so only the overflow messages in demos are stopped.\n");
				return;
			}
			if (!Hook<PrintFunction>(engine->Con_DPrintf, Con_DPrintf, &next_Con_DPrintf))
				Say("The messages of \"developer 1\" can't be changed in this version of the game.\n");
		}
	}

	bool IsOn(bxt_cvar* cvar)
	{
		return api->cvar_float(plugin, cvar) != 0;
	}

	void StartOutput()
	{
		main_thread = std::this_thread::get_id();
		normal = std::make_unique<Lines>(Decide, PrintNormal);
		developer = std::make_unique<Lines>(Decide, PrintDeveloper);

		if (!HookBXT("engine:Cbuf_AddText", Cbuf_AddText, &next_Cbuf_AddText))
			Say("Couldn't change the command queue, so demos can still print \"Cbuf_AddText: overflow\".\n");
		const bool hooked = HookBXT("engine:VGuiWrap2_ConPrintf", VGuiWrap2_ConPrintf, &next_VGuiWrap2_ConPrintf)
			&& HookBXT("engine:VGuiWrap2_ConDPrintf", VGuiWrap2_ConDPrintf, &next_VGuiWrap2_ConDPrintf);
		newer_console = hooked && api->game_function(plugin, "engine:VGuiWrap2_ConPrintf")
			&& api->game_function(plugin, "engine:VGuiWrap2_ConDPrintf");
		HookBXT("engine:Key_Event", Key_Event, &next_Key_Event);
		HookEngine();
	}

	void UpdateOutput()
	{
		HookEngine();
		if (!Works())
			return;
		Flush();
		ShowNormal(repeats.Check(Seconds()));
		#ifdef _WIN32
		if (GetAsyncKeyState(VK_RETURN) & 0x8000)
			enter_time = Seconds();
		#endif
	}

	void StopOutput()
	{
		if (Works()) {
			Flush();
			ShowNormal(repeats.Finish());
		}
		// The hooks are removed after this.
		pass = true;
	}

	void Say(const std::string& text)
	{
		if (Works()) {
			Flush();
			ShowNormal(repeats.Finish());
			seen = false;
		}
		shown->Print(text);
		Set passing(pass, true);
		api->print(plugin, text.c_str());
	}

	bool OutputWorks()
	{
		return seen;
	}
}
