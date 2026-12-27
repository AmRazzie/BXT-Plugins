#include <iostream>
#include <map>
#include <string>

#include "raw_mouse.hpp"

using namespace raw_input;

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

static bool Is(Point point, long x, long y)
{
	return point.x == x && point.y == y;
}

static void TestMouse()
{
	RawMouse mouse;
	mouse.Set({ 400, 300 });
	CHECK(Is(mouse.Position(), 400, 300));
	mouse.Move(5, -3);
	mouse.Move(1, 1);
	CHECK(Is(mouse.Position(), 406, 298));
	mouse.Set({ 400, 300 });
	CHECK(Is(mouse.Position(), 400, 300));

	// More than the screen, where the real cursor would stop.
	mouse.Move(-100000, 0);
	CHECK(Is(mouse.Position(), -99600, 300));

	// The first absolute position only says where the pen is.
	const Area screen{ -1000, 0, 2000, 1000 };
	mouse.Set({ 0, 0 });
	mouse.MoveTo(32768, 32768, screen);
	CHECK(Is(mouse.Position(), 0, 0));
	mouse.MoveTo(65535, 0, screen);
	CHECK(Is(mouse.Position(), 999, -500));
	mouse.ForgetAbsolute();
	mouse.MoveTo(0, 0, screen);
	CHECK(Is(mouse.Position(), 999, -500));
}

#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <Windows.h>

#include <bxt_plugin.h>
#include "HLSDK/common/cvardef.h"

BXT_PLUGIN_EXPORT int BXT_CALL bxt_plugin_main(const bxt_api* api, bxt_plugin* plugin);

// The plugin in a simulated game. Windows and its raw input are real.
namespace game
{
	static std::string printed;
	static std::map<bxt_event, bxt_event_fn> events;
	static bxt_command_fn status;
	static float enabled = 1;
	static cvar_t rawinput{ const_cast<char*>("m_rawinput"), nullptr, 0, 0, nullptr };
	static cvar_t other{ const_cast<char*>("sensitivity"), nullptr, 0, 3, &rawinput };
	static cvar_t* cvars = &other;
	// Whether this program is the client library, or a menu.
	static bool is_client = true;

	static BOOL (WINAPI* get)(LPPOINT);
	static BOOL (WINAPI* set)(int, int);

	static void BXT_CALL Print(bxt_plugin*, const char* text) { printed += text; }
	static void BXT_CALL On(bxt_plugin*, bxt_event event, bxt_event_fn function, void*) { events[event] = function; }
	static int BXT_CALL Command(bxt_plugin*, const char*, bxt_command_fn function, void*) { status = function; return 1; }
	static bxt_cvar* BXT_CALL CVar(bxt_plugin*, const char*, const char*) { return reinterpret_cast<bxt_cvar*>(&enabled); }
	static float BXT_CALL CVarFloat(bxt_plugin*, bxt_cvar*) { return enabled; }
	static int BXT_CALL BuildNumber(bxt_plugin*) { return 4554; }

	static void* BXT_CALL Interface(bxt_plugin*, const char* name)
	{
		return std::string(name) == "engine:cvar_vars" ? &cvars : nullptr;
	}

	static void* BXT_CALL Module(bxt_plugin*, const char*, size_t* size)
	{
		const auto base = reinterpret_cast<char*>(GetModuleHandleA(is_client ? NULL : "kernel32.dll"));
		const auto dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
		*size = reinterpret_cast<IMAGE_NT_HEADERS*>(base + dos->e_lfanew)->OptionalHeader.SizeOfImage;
		return base;
	}

	static int BXT_CALL Hook(bxt_plugin*, void* target, void* detour, void** original)
	{
		*original = target;
		if (target == reinterpret_cast<void*>(GetProcAddress(GetModuleHandleA("user32.dll"), "GetCursorPos")))
			get = reinterpret_cast<decltype(get)>(detour);
		else
			set = reinterpret_cast<decltype(set)>(detour);
		return 1;
	}

	static void Frame()
	{
		// Longer than the plugin waits between looking at the settings.
		Sleep(300);
		events[BXT_EVENT_FRAME](nullptr, "", nullptr);
	}

	static Point Get(bool client)
	{
		is_client = client;
		POINT point{ -1, -1 };
		CHECK(get(&point));
		return { point.x, point.y };
	}

	static void Set(bool client, int x, int y)
	{
		is_client = client;
		set(x, y);
	}

	static Point Cursor()
	{
		POINT point{ -1, -1 };
		GetCursorPos(&point);
		return { point.x, point.y };
	}

	static void MoveMouse(long dx, long dy)
	{
		INPUT input{};
		input.type = INPUT_MOUSE;
		input.mi.dx = dx;
		input.mi.dy = dy;
		input.mi.dwFlags = MOUSEEVENTF_MOVE;
		SendInput(1, &input, sizeof(input));
		Sleep(50);
	}

	static UINT RegisteredMice(HWND* target = nullptr)
	{
		RAWINPUTDEVICE devices[8];
		UINT count = 8;
		const auto found = GetRegisteredRawInputDevices(devices, &count, sizeof(RAWINPUTDEVICE));
		if (target && found == 1)
			*target = devices[0].hwndTarget;
		return found;
	}

	static bool Printed(const char* text)
	{
		const bool found = printed.find(text) != std::string::npos;
		printed.clear();
		return found;
	}
}

static void TestPlugin()
{
	using namespace game;

	bxt_api api{};
	api.version = 3;
	api.print = Print;
	api.on = On;
	api.command = Command;
	api.cvar = CVar;
	api.cvar_float = CVarFloat;
	api.get_interface = Interface;
	api.module = Module;
	api.hook = Hook;
	api.build_number = BuildNumber;

	// Raw input is only for the program in front.
	const auto window = CreateWindowA("STATIC", "raw-input-tests", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 0, 0, 300, 300,
		NULL, NULL, NULL, NULL);
	SetForegroundWindow(window);
	SetFocus(window);
	const auto pump = [] {
		MSG message;
		while (PeekMessageA(&message, NULL, 0, 0, PM_REMOVE))
			DispatchMessageA(&message);
	};
	pump();

	// Wine also accelerates the raw movement that comes from SendInput().
	int acceleration[3]{}, none[3]{};
	const bool accelerated = SystemParametersInfoA(SPI_GETMOUSE, 0, acceleration, 0)
		&& SystemParametersInfoA(SPI_SETMOUSE, 0, none, 0);

	CHECK(bxt_plugin_main(&api, nullptr) == 1);
	Set(true, 200, 200);
	CHECK(Is(Cursor(), 200, 200));
	Frame();
	CHECK(Printed("Raw input is on"));
	CHECK(RegisteredMice() == 1);
	CHECK(Is(Get(true), 200, 200));
	CHECK(Is(Get(false), 200, 200));

	MoveMouse(30, 20);
	const auto moved = Get(true);
	if (Is(moved, 200, 200)) {
		std::cout << "SKIPPED: this computer doesn't give raw input to the tests, so moving wasn't tested\n";
	} else {
		CHECK(Is(moved, 230, 220));
		Set(true, 200, 200);
		CHECK(Is(Get(true), 200, 200));

		// The view turns further than the edge of the screen, and the menus get the real cursor.
		for (int i = 0; i < 5; ++i)
			MoveMouse(-1000, 0);
		CHECK(Is(Get(true), -4800, 200));
		const auto cursor = Cursor();
		CHECK(cursor.x >= -1 && cursor.x < 200);
		CHECK(Is(Get(false), cursor.x, cursor.y));

		// What the mouse does between reading the position and moving the cursor back isn't lost.
		Set(true, 200, 200);
		MoveMouse(7, 0);
		Set(true, 200, 200);
		CHECK(Is(Get(true), 207, 200));

		// The movement in a menu doesn't turn the view after it.
		MoveMouse(50, 50);
		Set(false, 200, 200);
		CHECK(Is(Get(true), 200, 200));

		// The game's own message loop can get the messages first.
		MoveMouse(11, 0);
		pump();
		CHECK(Is(Get(true), 211, 200));

		// Off, so the client gets the real cursor.
		enabled = 0;
		Frame();
		MoveMouse(3, 3);
		const auto off = Cursor();
		CHECK(Is(Get(true), off.x, off.y));
		enabled = 1;
		Frame();
		CHECK(Is(Get(true), off.x, off.y));
	}

	printed.clear();
	enabled = 0;
	Frame();
	CHECK(Printed("Raw input is off"));
	CHECK(RegisteredMice() == 0);

	// The game's own raw input, which gets the mouse back.
	RAWINPUTDEVICE device{ 1, 2, 0, window };
	RegisterRawInputDevices(&device, 1, sizeof(device));
	enabled = 1;
	Frame();
	HWND target = NULL;
	CHECK(RegisteredMice(&target) == 1 && target != window);
	rawinput.value = 1;
	Frame();
	CHECK(Printed("m_rawinput 1"));
	CHECK(RegisteredMice(&target) == 1 && target == window);
	rawinput.value = 0;
	Frame();

	// The game takes it while the plugin is on.
	RegisterRawInputDevices(&device, 1, sizeof(device));
	Frame();
	CHECK(RegisteredMice(&target) == 1 && target != window);

	is_client = true;
	status(nullptr, 0, nullptr, nullptr);
	std::cout << printed;
	CHECK(Printed("Game version 4554, client library found"));

	events[BXT_EVENT_UNLOAD](nullptr, "", nullptr);
	CHECK(RegisteredMice(&target) == 1 && target == window);
	const auto cursor = Cursor();
	CHECK(Is(Get(true), cursor.x, cursor.y));

	// It can be loaded again.
	CHECK(bxt_plugin_main(&api, nullptr) == 1);
	events[BXT_EVENT_UNLOAD](nullptr, "", nullptr);
	DestroyWindow(window);

	if (accelerated)
		SystemParametersInfoA(SPI_SETMOUSE, 0, acceleration, 0);
}
#endif

int main()
{
	TestMouse();
#ifdef _WIN32
	TestPlugin();
#endif
	std::cout << checks - failures << " of " << checks << " checks passed\n";
	return failures != 0;
}
