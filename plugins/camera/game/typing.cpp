#include "typing.hpp"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

namespace camera
{
#ifdef _WIN32
	namespace
	{
		HHOOK hook = nullptr;
		void (*receiver)(const std::string&) = nullptr;
		wchar_t waiting = 0; // An accent that goes on the next letter.

		std::string Utf8(const wchar_t* text, int length)
		{
			char bytes[32];
			const int size = WideCharToMultiByte(CP_UTF8, 0, text, length, bytes, sizeof(bytes), nullptr, nullptr);
			return std::string(bytes, size > 0 ? size : 0);
		}

		// The accent as it is added to a letter, or 0.
		wchar_t Combining(wchar_t accent)
		{
			switch (accent) {
			case 0x00B4: return 0x0301;
			case 0x0060: return 0x0300;
			case 0x00A8: return 0x0308;
			case 0x005E: return 0x0302;
			case 0x007E: return 0x0303;
			case 0x00B0: return 0x030A;
			default: return 0;
			}
		}

		void Pressed(const MSG& message)
		{
			BYTE state[256];
			if (!GetKeyboardState(state))
				return;
			// ALT is often held for the pointer. Only AltGr, which is CTRL and ALT, changes letters.
			if (!(state[VK_CONTROL] & 0x80))
				state[VK_MENU] = state[VK_LMENU] = state[VK_RMENU] = 0;
			wchar_t text[8];
			const auto layout = GetKeyboardLayout(0);
			// The last argument keeps this from changing what the game gets.
			const int length = ToUnicodeEx(static_cast<UINT>(message.wParam), (message.lParam >> 16) & 0xFF, state, text, 8, 4, layout);
			if (length < 0) {
				waiting = text[0];
				return;
			}
			if (length == 0 || text[0] < ' ' || text[0] == 0x7F)
				return;
			const wchar_t accent = waiting;
			waiting = 0;
			if (accent) {
				const wchar_t parts[2] = { text[0], Combining(accent) };
				wchar_t both[4];
				if (text[0] == ' ') {
					receiver(Utf8(&accent, 1));
					return;
				}
				if (parts[1] && FoldStringW(MAP_PRECOMPOSED, parts, 2, both, 4) == 1) {
					receiver(Utf8(both, 1));
					return;
				}
				receiver(Utf8(&accent, 1));
			}
			receiver(Utf8(text, length));
		}

		LRESULT CALLBACK Messages(int code, WPARAM removed, LPARAM data)
		{
			const auto& message = *reinterpret_cast<const MSG*>(data);
			if (code == HC_ACTION && removed == PM_REMOVE && (message.message == WM_KEYDOWN || message.message == WM_SYSKEYDOWN))
				Pressed(message);
			return CallNextHookEx(hook, code, removed, data);
		}
	}

	bool StartTyping(void (*typed)(const std::string& text))
	{
		receiver = typed;
		// Only for the thread of the game, which is the one that loads plugins.
		if (!hook)
			hook = SetWindowsHookExW(WH_GETMESSAGE, Messages, nullptr, GetCurrentThreadId());
		return hook != nullptr;
	}

	void StopTyping()
	{
		if (hook)
			UnhookWindowsHookEx(hook);
		hook = nullptr;
		waiting = 0;
	}
#else
	bool StartTyping(void (*)(const std::string&))
	{
		return false;
	}

	void StopTyping() {}
#endif
}
