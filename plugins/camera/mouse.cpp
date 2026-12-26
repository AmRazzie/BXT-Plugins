#include "mouse.hpp"

#ifdef _WIN32

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <Windows.h>

namespace camera
{
	bool ReadMouse(int& x, int& y)
	{
		const HWND window = GetForegroundWindow();
		DWORD process = 0;
		RECT area;
		POINT pointer;
		if (!window || !GetWindowThreadProcessId(window, &process) || process != GetCurrentProcessId()
			|| !GetClientRect(window, &area) || !GetCursorPos(&pointer))
			return false;
		POINT middle = { area.right / 2, area.bottom / 2 };
		if (!ClientToScreen(window, &middle))
			return false;
		x = pointer.x - middle.x;
		y = pointer.y - middle.y;
		if (x || y)
			SetCursorPos(middle.x, middle.y);
		return true;
	}
}

#else

namespace camera
{
	bool ReadMouse(int&, int&)
	{
		return false;
	}
}

#endif
