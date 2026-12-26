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
		// The game can keep the pointer in a part of the window. In the middle of that, it can move in all directions.
		RECT allowed, both;
		if (GetClipCursor(&allowed) && IntersectRect(&both, &area, &allowed))
			area = both;
		POINT middle = { middle_x, middle_y };
		const LONG room_x = (area.right - area.left) / 4, room_y = (area.bottom - area.top) / 4;
		RECT inside = area;
		InflateRect(&inside, -room_x, -room_y);
		if (!PtInRect(&inside, middle))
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

	std::string PointerText()
	{
		const auto text = [](const RECT& area) {
			return std::to_string(area.left) + " " + std::to_string(area.top) + " to " + std::to_string(area.right) + " " + std::to_string(area.bottom);
		};
		POINT pointer = {};
		RECT window = {}, allowed = {};
		CURSORINFO info = {};
		info.cbSize = sizeof(info);
		GetCursorPos(&pointer);
		GetWindowRect(GetForegroundWindow(), &window);
		GetClipCursor(&allowed);
		GetCursorInfo(&info);
		return "pointer: " + std::to_string(pointer.x) + " " + std::to_string(pointer.y) + ", window: " + text(window)
			+ ", allowed: " + text(allowed) + ", visible: " + (info.flags & CURSOR_SHOWING ? "yes" : "no");
	}
}

#else

namespace camera
{
	bool MovePointer(int, int, int&, int&)
	{
		return false;
	}

	std::string PointerText()
	{
		return "";
	}
}

#endif
