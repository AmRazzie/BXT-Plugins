// Raw mouse input that keeps the cursor working in menus.
//
// The client library turns the view by reading the position of the Windows cursor, which has the acceleration and the
// speed from the Windows settings in it. RInput fixes that by changing GetCursorPos() for the whole game, but then the
// menus get a position that isn't where the cursor is. This plugin only changes it for the client library.

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <Windows.h>

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>

#ifdef _MSC_VER
#include <intrin.h>
#define RETURN_ADDRESS() _ReturnAddress()
#else
#define RETURN_ADDRESS() __builtin_return_address(0)
#endif

#include <bxt_plugin.h>
#include "HLSDK/common/cvardef.h"

#include "raw_mouse.hpp"

using namespace raw_input;

namespace
{
	constexpr char WINDOW_CLASS[] = "bxt_raw_input";
	constexpr USHORT USAGE_PAGE_GENERIC = 1, USAGE_MOUSE = 2;
	constexpr ULONGLONG CHECK_INTERVAL = 250; // Milliseconds.

	enum class State
	{
		STARTING,
		ACTIVE,
		DISABLED,
		GAME_HAS_IT,
		RINPUT,
		FAILED,
	};

	const bxt_api* api;
	bxt_plugin* plugin;
	bxt_cvar* enabled;

	HWND window;
	DWORD main_thread;
	RawMouse mouse;
	std::atomic<State> state{ State::STARTING };
	ULONGLONG last_check;

	// Who had the raw input of the mouse before this plugin.
	RAWINPUTDEVICE previous;
	bool has_previous;

	// The client library, which can be loaded again at another address.
	std::atomic<uintptr_t> client_begin{ 0 }, client_end{ 0 };

	// For bxt_rawinput_status.
	std::atomic<unsigned> events{ 0 }, client_calls{ 0 }, other_calls{ 0 };

	BOOL (WINAPI* next_GetCursorPos)(LPPOINT);
	BOOL (WINAPI* next_SetCursorPos)(int, int);

	bool OnMainThread()
	{
		return GetCurrentThreadId() == main_thread;
	}

	void FindClient()
	{
		size_t size = 0;
		const auto base = reinterpret_cast<uintptr_t>(api->module(plugin, "client", &size));
		client_begin = base;
		client_end = base ? base + size : 0;
	}

	bool IsClient(const void* address)
	{
		// The API can only be used from the main thread.
		if (OnMainThread())
			FindClient();
		const auto value = reinterpret_cast<uintptr_t>(address);
		return value >= client_begin && value < client_end;
	}

	void OnRawInput(HRAWINPUT handle)
	{
		RAWINPUT input;
		UINT size = sizeof(input);
		// Devices other than mice can need more space, but only mice are registered.
		if (GetRawInputData(handle, RID_INPUT, &input, &size, sizeof(RAWINPUTHEADER)) == static_cast<UINT>(-1)
			|| input.header.dwType != RIM_TYPEMOUSE)
			return;

		++events;
		const auto& data = input.data.mouse;
		if (data.usFlags & MOUSE_MOVE_ABSOLUTE) {
			const bool all = (data.usFlags & MOUSE_VIRTUAL_DESKTOP) != 0;
			mouse.MoveTo(data.lLastX, data.lLastY, {
				all ? GetSystemMetrics(SM_XVIRTUALSCREEN) : 0,
				all ? GetSystemMetrics(SM_YVIRTUALSCREEN) : 0,
				GetSystemMetrics(all ? SM_CXVIRTUALSCREEN : SM_CXSCREEN),
				GetSystemMetrics(all ? SM_CYVIRTUALSCREEN : SM_CYSCREEN),
			});
		} else {
			mouse.Move(data.lLastX, data.lLastY);
		}
	}

	LRESULT CALLBACK WindowProc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam)
	{
		if (message == WM_INPUT)
			OnRawInput(reinterpret_cast<HRAWINPUT>(lparam));
		// Windows also wants this for WM_INPUT, to free it.
		return DefWindowProcA(hwnd, message, wparam, lparam);
	}

	// Handles the movement that is still waiting, so the game always gets the newest position. The game's own message
	// loop can handle some of it too, which gives the same result.
	void ReadWaitingInput()
	{
		if (!OnMainThread())
			return;
		MSG message;
		// Without the last flag this could also run the game's window procedure in the middle of its code.
		while (PeekMessageA(&message, window, WM_INPUT, WM_INPUT, PM_REMOVE | (QS_RAWINPUT << 16)))
			DispatchMessageA(&message);
	}

	BOOL WINAPI HookedGetCursorPos(LPPOINT point)
	{
		const bool client = IsClient(RETURN_ADDRESS());
		++(client ? client_calls : other_calls);
		if (!client || !point || state != State::ACTIVE)
			return next_GetCursorPos(point);

		ReadWaitingInput();
		const auto position = mouse.Position();
		point->x = position.x;
		point->y = position.y;
		return TRUE;
	}

	BOOL WINAPI HookedSetCursorPos(int x, int y)
	{
		// The engine moves the cursor back after a menu, and what the mouse did in the menu shouldn't turn the view.
		// The client does it right after reading the position, and what the mouse did since then should.
		if (state == State::ACTIVE && !IsClient(RETURN_ADDRESS()))
			ReadWaitingInput();
		// Even if Windows doesn't allow moving the cursor, or the view would keep turning.
		mouse.Set({ x, y });
		return next_SetCursorPos(x, y);
	}

	bool FindRegistration(RAWINPUTDEVICE& out)
	{
		RAWINPUTDEVICE devices[32];
		UINT count = 32;
		const auto found = GetRegisteredRawInputDevices(devices, &count, sizeof(RAWINPUTDEVICE));
		if (found == static_cast<UINT>(-1))
			return false;
		for (UINT i = 0; i < found; ++i) {
			if (devices[i].usUsagePage == USAGE_PAGE_GENERIC && devices[i].usUsage == USAGE_MOUSE) {
				out = devices[i];
				return true;
			}
		}
		return false;
	}

	// Only one window in the game can have the raw input of the mouse.
	bool Register()
	{
		RAWINPUTDEVICE current;
		const bool taken = FindRegistration(current);
		if (taken && current.hwndTarget == window)
			return true;

		RAWINPUTDEVICE device{ USAGE_PAGE_GENERIC, USAGE_MOUSE, 0, window };
		if (!RegisterRawInputDevices(&device, 1, sizeof(device)))
			return false;
		has_previous = taken;
		if (taken)
			previous = current;
		return true;
	}

	void Unregister()
	{
		RAWINPUTDEVICE current;
		// The game may have already taken it back.
		if (!FindRegistration(current) || current.hwndTarget != window)
			return;
		RAWINPUTDEVICE device{ USAGE_PAGE_GENERIC, USAGE_MOUSE, RIDEV_REMOVE, NULL };
		RegisterRawInputDevices(&device, 1, sizeof(device));
		if (has_previous)
			RegisterRawInputDevices(&previous, 1, sizeof(previous));
		has_previous = false;
	}

	// Newer versions of the game have m_rawinput.
	bool GameUsesRawInput()
	{
		const auto list = static_cast<cvar_t**>(api->get_interface(plugin, "engine:cvar_vars"));
		for (auto cvar = list ? *list : nullptr; cvar; cvar = cvar->next) {
			if (cvar->name && _stricmp(cvar->name, "m_rawinput") == 0)
				return cvar->value != 0;
		}
		return false;
	}

	State Decide()
	{
		if (api->cvar_float(plugin, enabled) == 0)
			return State::DISABLED;
		if (GetModuleHandleA("RInput.dll"))
			return State::RINPUT;
		if (GameUsesRawInput())
			return State::GAME_HAS_IT;
		return Register() ? State::ACTIVE : State::FAILED;
	}

	const char* Describe(State value)
	{
		switch (value) {
		case State::ACTIVE:
			return "Raw input is on.\n";
		case State::DISABLED:
			return "Raw input is off. Use bxt_rawinput 1 to turn it on.\n";
		case State::GAME_HAS_IT:
			return "The game's own raw input is on (m_rawinput 1), so this plugin does nothing.\n";
		case State::RINPUT:
			return "RInput is running, so this plugin does nothing. Start the game without RInput to use it.\n";
		case State::FAILED:
			return "Windows didn't allow using raw input, so the mouse works like without this plugin.\n";
		default:
			return "Raw input hasn't started yet.\n";
		}
	}

	void Update()
	{
		const auto old = state.load();
		const auto now = Decide();
		if (now == old)
			return;

		if (now == State::ACTIVE) {
			// Continue from where the cursor is, so the view doesn't jump.
			POINT position{};
			next_GetCursorPos(&position);
			mouse.Set({ position.x, position.y });
			mouse.ForgetAbsolute();
		} else {
			Unregister();
		}
		state = now;
		api->print(plugin, Describe(now));
	}

	void BXT_CALL OnFrame(bxt_plugin*, const char*, void*)
	{
		// In menus nothing else might read it.
		ReadWaitingInput();

		const auto now = GetTickCount64();
		if (state != State::STARTING && now - last_check < CHECK_INTERVAL)
			return;
		last_check = now;
		Update();
	}

	void BXT_CALL PrintStatus(bxt_plugin*, int, const char* const*, void*)
	{
		api->print(plugin, Describe(state));

		FindClient();
		char line[256];
		snprintf(line, sizeof(line),
			"Game version %d, client library %s. Mouse events: %u. Cursor reads by the client: %u, by others: %u.\n",
			api->build_number(plugin), client_begin ? "found" : "not found", events.load(), client_calls.load(),
			other_calls.load());
		api->print(plugin, line);
	}

	HINSTANCE Instance()
	{
		HMODULE module = NULL;
		GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
			reinterpret_cast<const char*>(&WindowProc), &module);
		return module;
	}

	bool CreateInputWindow()
	{
		WNDCLASSA window_class{};
		window_class.lpfnWndProc = WindowProc;
		window_class.hInstance = Instance();
		window_class.lpszClassName = WINDOW_CLASS;
		if (!RegisterClassA(&window_class))
			return false;
		window = CreateWindowA(WINDOW_CLASS, "", 0, 0, 0, 0, 0, HWND_MESSAGE, NULL, window_class.hInstance, NULL);
		if (!window)
			UnregisterClassA(WINDOW_CLASS, window_class.hInstance);
		return window != NULL;
	}

	void DestroyInputWindow()
	{
		DestroyWindow(window);
		window = NULL;
		// Or the class would point to code that isn't there after the plugin is unloaded.
		UnregisterClassA(WINDOW_CLASS, Instance());
	}

	void BXT_CALL OnUnload(bxt_plugin*, const char*, void*)
	{
		// The hooks are removed after this, and only use the game's functions until then.
		state = State::DISABLED;
		Unregister();
		DestroyInputWindow();
	}

	template<typename T>
	bool Hook(const char* name, T detour, T* next)
	{
		// From user32.dll and not from this library's imports, which can be a jump to it.
		const auto target = GetProcAddress(GetModuleHandleA("user32.dll"), name);
		return target && api->hook(plugin, reinterpret_cast<void*>(target), reinterpret_cast<void*>(detour),
			reinterpret_cast<void**>(next));
	}
}

BXT_PLUGIN_EXPORT int BXT_CALL bxt_plugin_main(const bxt_api* bxt, bxt_plugin* self)
{
	if (bxt->version < 3)
		return 0;

	api = bxt;
	plugin = self;
	main_thread = GetCurrentThreadId();

	enabled = api->cvar(plugin, "bxt_rawinput", "1");
	if (!enabled || !api->command(plugin, "bxt_rawinput_status", PrintStatus, NULL))
		return 0;

	if (!Hook("GetCursorPos", HookedGetCursorPos, &next_GetCursorPos)
		|| !Hook("SetCursorPos", HookedSetCursorPos, &next_SetCursorPos)) {
		api->print(plugin, "Couldn't change the game's cursor functions.\n");
		return 0;
	}
	if (!CreateInputWindow()) {
		api->print(plugin, "Couldn't make a window for raw input.\n");
		return 0;
	}

	api->on(plugin, BXT_EVENT_FRAME, OnFrame, NULL);
	api->on(plugin, BXT_EVENT_UNLOAD, OnUnload, NULL);
	return 1;
}
