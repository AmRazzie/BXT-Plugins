// The part of mouse.hpp that needs Windows.
#include "mouse.hpp"

#ifdef _WIN32

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <Windows.h>

namespace camera
{
	bool MovePointer(int middle_x, int middle_y, int& x, int& y)
	{
		static POINT last = {};
		const HWND window = GetForegroundWindow();
		DWORD process = 0;
		RECT area;
		POINT pointer;
		if (!window || !GetWindowThreadProcessId(window, &process) || process != GetCurrentProcessId()
			|| !GetWindowRect(window, &area) || !GetCursorPos(&pointer))
			return false;
		POINT middle = { middle_x, middle_y };
		if (!PtInRect(&area, middle))
			middle = { (area.left + area.right) / 2, (area.top + area.bottom) / 2 };
		x = pointer.x - last.x;
		y = pointer.y - last.y;
		if (pointer.x != middle.x || pointer.y != middle.y)
			SetCursorPos(middle.x, middle.y);
		// With a scaled screen, this can be a little different from what was set.
		if (!GetCursorPos(&last))
			last = middle;
		return true;
	}
}

#else

namespace camera
{
	bool MovePointer(int, int, int&, int&)
	{
		return false;
	}
}

#endif
