#include "screen.hpp"

#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#include <windowsx.h>
#include <GL/gl.h>
#endif

#include <algorithm>
#include <string>

#include "shared.hpp"

namespace console
{
	#ifdef _WIN32
	namespace
	{
		constexpr GLenum TEXTURE0 = 0x84C0, TEXTURE1 = 0x84C1, ACTIVE_TEXTURE = 0x84E0, CURRENT_PROGRAM = 0x8B8D;
		// The game chooses the numbers of its textures itself, starting from low ones, so this is far away from them.
		constexpr GLuint FONT_TEXTURE = 0x42585451;
		constexpr int FONT_TEXTURE_SIZE = 512, FIRST_CHARACTER = 32, CHARACTERS = 224, CHARACTERS_IN_ROW = 16;
		// The key under Esc, which has another letter on it in each country.
		constexpr int CONSOLE_SCAN_CODE = 0x29;

		struct Color
		{
			float r, g, b, a;
		};
		constexpr Color FRAME{ 0.15f, 0.16f, 0.165f, 0.97f }, TITLE{ 0.2f, 0.215f, 0.225f, 1 }, INSIDE{ 0.09f, 0.1f, 0.1f, 1 },
			ACCENT{ 0.89f, 0.6f, 0.18f, 1 }, TEXT{ 0.9f, 0.9f, 0.88f, 1 }, TIME{ 0.5f, 0.53f, 0.55f, 1 },
			TYPED{ 0.95f, 0.76f, 0.31f, 1 }, PROBLEM{ 1, 0.49f, 0.42f, 1 };

		struct Area
		{
			int left, top, right, bottom;
			bool Has(int x, int y) const { return x >= left && x < right && y >= top && y < bottom; }
		};

		struct Font
		{
			HGLRC context;
			int wanted, width, height, cell_width, cell_height;
		};

		BOOL (WINAPI* next_wglSwapBuffers)(HDC);
		bool hook_tried, usable, map_running;
		bool drawing;
		Font font;
		Area close_button;

		HWND game_window;
		WNDPROC next_procedure;
		bool unicode;
		// Keys that went to the console, so that the game doesn't get only their end.
		bool taken[256];
		// The letter of the key that opened the console comes after the key.
		bool skip_letter;
		int wheel;

		unsigned frames_drawn, messages_seen;

		// The start of a surrogate pair and letters of other languages aren't in the font, and the game doesn't know them.
		std::string ToGameText(const wchar_t* text, int length)
		{
			char out[1024];
			const int size = WideCharToMultiByte(CP_ACP, 0, text, length, out, sizeof(out), nullptr, nullptr);
			return std::string(out, std::max(size, 0));
		}

		void Paste()
		{
			if (!OpenClipboard(game_window))
				return;
			if (const auto data = GetClipboardData(CF_UNICODETEXT)) {
				if (const auto text = static_cast<const wchar_t*>(GlobalLock(data))) {
					window->Type(ToGameText(text, static_cast<int>(std::min<size_t>(wcslen(text), Window::MAX_INPUT))));
					GlobalUnlock(data);
				}
			}
			CloseClipboard();
		}

		bool Pressed(int key)
		{
			return (GetKeyState(key) & 0x8000) != 0;
		}

		void OnKey(WPARAM key)
		{
			const auto press = [](Key what) {
				const auto command = window->Press(what, typed->All());
				if (!command.empty())
					RunTyped(command);
			};
			switch (key) {
			case VK_LEFT: press(Key::LEFT); break;
			case VK_RIGHT: press(Key::RIGHT); break;
			case VK_HOME: press(Key::HOME); break;
			case VK_END: press(Key::END); break;
			case VK_BACK: press(Key::BACKSPACE); break;
			case VK_DELETE: press(Key::DELETE_NEXT); break;
			case VK_UP: press(Key::OLDER); break;
			case VK_DOWN: press(Key::NEWER); break;
			case VK_PRIOR: press(Key::PAGE_UP); break;
			case VK_NEXT: press(Key::PAGE_DOWN); break;
			case VK_RETURN: press(Key::ENTER); break;
			case VK_ESCAPE: press(Key::CLOSE); break;
			case 'V':
				if (Pressed(VK_CONTROL) && !Pressed(VK_MENU))
					Paste();
				break;
			}
		}

		// Returns true if the game shouldn't get the message.
		bool OnMessage(UINT message, WPARAM wparam, LPARAM lparam)
		{
			const auto key = wparam & 0xFF;
			switch (message) {
			case WM_KEYDOWN: {
				const bool repeated = (lparam & (1 << 30)) != 0;
				// With Shift it's always the game's own console, in case this one doesn't work.
				if (((lparam >> 16) & 0xFF) == CONSOLE_SCAN_CODE && !(lparam & (1 << 24)) && !Pressed(VK_SHIFT)
					&& (usable || window->IsOpen())) {
					if (!repeated)
						window->IsOpen() ? window->Close() : window->Open();
					skip_letter = true;
					taken[key] = true;
					return true;
				}
				if (!window->IsOpen())
					return false;
				skip_letter = false;
				taken[key] = true;
				OnKey(wparam);
				return true;
			}
			case WM_KEYUP: {
				const bool was_taken = taken[key];
				taken[key] = false;
				return was_taken;
			}
			case WM_CHAR:
				if (skip_letter)
					return true;
				if (!window->IsOpen())
					return false;
				if (unicode) {
					const auto letter = static_cast<wchar_t>(wparam);
					window->Type(ToGameText(&letter, 1));
				} else {
					window->Type(std::string(1, static_cast<char>(wparam)));
				}
				return true;
			case WM_DEADCHAR:
				return window->IsOpen();
			case WM_LBUTTONDOWN:
				if (window->IsOpen() && close_button.Has(GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam))) {
					window->Close();
					return true;
				}
				return window->IsOpen();
			case WM_MOUSEWHEEL:
				if (!window->IsOpen())
					return false;
				wheel += GET_WHEEL_DELTA_WPARAM(wparam);
				window->Scroll(wheel / WHEEL_DELTA * 3);
				wheel %= WHEEL_DELTA;
				return true;
			case WM_MOUSEMOVE:
			case WM_LBUTTONDBLCLK:
			case WM_RBUTTONDOWN:
			case WM_RBUTTONDBLCLK:
			case WM_MBUTTONDOWN:
			case WM_MBUTTONDBLCLK:
				return window->IsOpen();
			}
			return false;
		}

		LRESULT CALLBACK Procedure(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam)
		{
			++messages_seen;
			if (usable || window->IsOpen() || message == WM_KEYUP || (message == WM_CHAR && skip_letter)) {
				if (OnMessage(message, wparam, lparam))
					return 0;
			}
			if (message == WM_KEYDOWN)
				skip_letter = false;
			return unicode ? CallWindowProcW(next_procedure, hwnd, message, wparam, lparam)
				: CallWindowProcA(next_procedure, hwnd, message, wparam, lparam);
		}

		LONG SetProcedure(WNDPROC procedure)
		{
			const auto value = static_cast<LONG>(reinterpret_cast<LONG_PTR>(procedure));
			return unicode ? SetWindowLongW(game_window, GWL_WNDPROC, value) : SetWindowLongA(game_window, GWL_WNDPROC, value);
		}

		LONG CurrentProcedure()
		{
			return unicode ? GetWindowLongW(game_window, GWL_WNDPROC) : GetWindowLongA(game_window, GWL_WNDPROC);
		}

		void ReleaseWindow()
		{
			if (!game_window)
				return;
			if (IsWindow(game_window)) {
				if (CurrentProcedure() == static_cast<LONG>(reinterpret_cast<LONG_PTR>(&Procedure))) {
					SetProcedure(next_procedure);
				} else {
					// Something else came in front of this and still calls it, so the code has to stay in memory.
					HMODULE module;
					GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
						reinterpret_cast<LPCSTR>(&Procedure), &module);
				}
			}
			game_window = nullptr;
		}

		void TakeWindow(HWND found)
		{
			if (found == game_window || !found || GetWindowThreadProcessId(found, nullptr) != GetCurrentThreadId())
				return;
			ReleaseWindow();
			game_window = found;
			unicode = IsWindowUnicode(found) != FALSE;
			next_procedure = reinterpret_cast<WNDPROC>(static_cast<LONG_PTR>(CurrentProcedure()));
			SetProcedure(Procedure);
		}

		bool MakeFont(int wanted)
		{
			const auto context = wglGetCurrentContext();
			if (font.context == context && font.wanted == wanted)
				return font.width > 0;
			font = { context, wanted };

			BITMAPINFO info{};
			info.bmiHeader.biSize = sizeof(info.bmiHeader);
			info.bmiHeader.biWidth = FONT_TEXTURE_SIZE;
			info.bmiHeader.biHeight = -FONT_TEXTURE_SIZE;
			info.bmiHeader.biPlanes = 1;
			info.bmiHeader.biBitCount = 32;
			void* pixels = nullptr;
			const auto dc = CreateCompatibleDC(nullptr);
			const auto bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &pixels, nullptr, 0);
			const auto face = CreateFontA(-wanted, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_TT_PRECIS,
				CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, FIXED_PITCH | FF_MODERN, "Consolas");
			if (dc && bitmap && face) {
				const auto old_bitmap = SelectObject(dc, bitmap);
				const auto old_face = SelectObject(dc, face);
				TEXTMETRICA metrics;
				GetTextMetricsA(dc, &metrics);
				font.width = metrics.tmAveCharWidth;
				font.height = metrics.tmHeight;
				// With some space, so that the letters don't get a part of the next one.
				font.cell_width = font.width + 2;
				font.cell_height = font.height + 2;

				SetBkMode(dc, TRANSPARENT);
				SetTextColor(dc, RGB(255, 255, 255));
				for (int i = 0; i < CHARACTERS; ++i) {
					const char letter = static_cast<char>(FIRST_CHARACTER + i);
					TextOutA(dc, i % CHARACTERS_IN_ROW * font.cell_width, i / CHARACTERS_IN_ROW * font.cell_height, &letter, 1);
				}
				GdiFlush();

				std::string alpha(FONT_TEXTURE_SIZE * FONT_TEXTURE_SIZE, '\0');
				for (size_t i = 0; i < alpha.size(); ++i)
					alpha[i] = static_cast<const char*>(pixels)[i * 4 + 1];
				glPushClientAttrib(GL_CLIENT_PIXEL_STORE_BIT);
				glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
				glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
				glPixelStorei(GL_UNPACK_SKIP_ROWS, 0);
				glPixelStorei(GL_UNPACK_SKIP_PIXELS, 0);
				glBindTexture(GL_TEXTURE_2D, FONT_TEXTURE);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
				glTexImage2D(GL_TEXTURE_2D, 0, GL_ALPHA, FONT_TEXTURE_SIZE, FONT_TEXTURE_SIZE, 0, GL_ALPHA, GL_UNSIGNED_BYTE, alpha.data());
				glPopClientAttrib();

				SelectObject(dc, old_bitmap);
				SelectObject(dc, old_face);
			}
			if (face)
				DeleteObject(face);
			if (bitmap)
				DeleteObject(bitmap);
			if (dc)
				DeleteDC(dc);
			return font.width > 0;
		}

		void Fill(const Area& area, const Color& color)
		{
			glDisable(GL_TEXTURE_2D);
			glColor4f(color.r, color.g, color.b, color.a);
			glBegin(GL_QUADS);
			glVertex2i(area.left, area.top);
			glVertex2i(area.right, area.top);
			glVertex2i(area.right, area.bottom);
			glVertex2i(area.left, area.bottom);
			glEnd();
		}

		void Write(int x, int y, const std::string& text, const Color& color)
		{
			glEnable(GL_TEXTURE_2D);
			glBindTexture(GL_TEXTURE_2D, FONT_TEXTURE);
			glColor4f(color.r, color.g, color.b, color.a);
			glBegin(GL_QUADS);
			for (const char c : text) {
				const int i = static_cast<unsigned char>(c) - FIRST_CHARACTER;
				if (i > 0 && i < CHARACTERS) {
					const float left = static_cast<float>(i % CHARACTERS_IN_ROW * font.cell_width) / FONT_TEXTURE_SIZE;
					const float top = static_cast<float>(i / CHARACTERS_IN_ROW * font.cell_height) / FONT_TEXTURE_SIZE;
					const float right = left + static_cast<float>(font.width) / FONT_TEXTURE_SIZE;
					const float bottom = top + static_cast<float>(font.height) / FONT_TEXTURE_SIZE;
					glTexCoord2f(left, top);
					glVertex2i(x, y);
					glTexCoord2f(right, top);
					glVertex2i(x + font.width, y);
					glTexCoord2f(right, bottom);
					glVertex2i(x + font.width, y + font.height);
					glTexCoord2f(left, bottom);
					glVertex2i(x, y + font.height);
				}
				x += font.width;
			}
			glEnd();
		}

		void DrawWindow(int width, int height)
		{
			if (!MakeFont(std::clamp(height / 45, 13, 28)))
				return;
			const int space = font.height / 2;
			const Area all{ width / 20, height / 12, width - width / 20, height - height / 7 };
			const Area title{ all.left, all.top, all.right, all.top + font.height + space };
			const Area input{ all.left + space, all.bottom - space - font.height - space, all.right - space, all.bottom - space };
			const Area inside{ input.left, title.bottom + space, input.right, input.top - space };
			close_button = { title.right - font.width - 2 * space, title.top, title.right, title.bottom };

			Fill(all, FRAME);
			Fill(title, TITLE);
			Write(title.left + space, title.top + space / 2, "Console", TEXT);
			Write(close_button.left + space, title.top + space / 2, "x", TEXT);
			Fill(inside, INSIDE);

			constexpr int TIME_COLUMNS = 10;
			const int left = inside.left + space;
			const int columns = (inside.right - space - left) / font.width - TIME_COLUMNS;
			const int count = (inside.bottom - inside.top - space) / font.height;
			if (columns > 0 && count > 0) {
				int y = inside.top + space / 2;
				for (const auto& row : window->Rows(columns, count)) {
					Write(left, y, row.time, TIME);
					Write(left + TIME_COLUMNS * font.width, y, row.text,
						row.kind == LineKind::TYPED ? TYPED : row.kind == LineKind::PROBLEM ? PROBLEM : TEXT);
					y += font.height;
				}
			}

			Fill({ input.left - 1, input.top - 1, input.right + 1, input.bottom + 1 }, ACCENT);
			Fill(input, INSIDE);
			const auto fits = static_cast<size_t>(std::max((input.right - input.left - 2 * space) / font.width, 2));
			const auto caret = window->Caret();
			// The part with the caret, if the text is too long.
			const auto start = caret >= fits ? caret - fits + 1 : 0;
			const int x = input.left + space, y = input.top + space / 2;
			Write(x, y, window->Input().substr(start, fits), TEXT);
			if (GetTickCount() / 500 % 2 == 0) {
				const int caret_x = x + static_cast<int>(caret - start) * font.width;
				Fill({ caret_x, y, caret_x + std::max(font.width / 6, 1), y + font.height }, TEXT);
			}
		}

		void Draw()
		{
			RECT client;
			if (!game_window || !GetClientRect(game_window, &client) || client.right <= 0 || client.bottom <= 0)
				return;

			const auto active_texture = reinterpret_cast<void (WINAPI*)(GLenum)>(wglGetProcAddress("glActiveTextureARB"));
			const auto use_program = reinterpret_cast<void (WINAPI*)(GLuint)>(wglGetProcAddress("glUseProgram"));
			GLint texture = TEXTURE0, program = 0, mode = GL_MODELVIEW;
			if (active_texture)
				glGetIntegerv(ACTIVE_TEXTURE, &texture);
			if (use_program)
				glGetIntegerv(CURRENT_PROGRAM, &program);
			glGetIntegerv(GL_MATRIX_MODE, &mode);

			glPushAttrib(GL_ALL_ATTRIB_BITS);
			if (program)
				use_program(0);
			if (active_texture) {
				active_texture(TEXTURE1);
				glDisable(GL_TEXTURE_2D);
				active_texture(TEXTURE0);
			}
			glMatrixMode(GL_TEXTURE);
			glPushMatrix();
			glLoadIdentity();
			glMatrixMode(GL_PROJECTION);
			glPushMatrix();
			glLoadIdentity();
			glOrtho(0, client.right, client.bottom, 0, -1, 1);
			glMatrixMode(GL_MODELVIEW);
			glPushMatrix();
			glLoadIdentity();

			glViewport(0, 0, client.right, client.bottom);
			for (const auto what : { GL_DEPTH_TEST, GL_CULL_FACE, GL_ALPHA_TEST, GL_FOG, GL_LIGHTING, GL_SCISSOR_TEST, GL_STENCIL_TEST,
				GL_TEXTURE_GEN_S, GL_TEXTURE_GEN_T })
				glDisable(what);
			glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
			glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
			glEnable(GL_BLEND);
			glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
			glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);

			DrawWindow(client.right, client.bottom);

			glMatrixMode(GL_MODELVIEW);
			glPopMatrix();
			glMatrixMode(GL_PROJECTION);
			glPopMatrix();
			glMatrixMode(GL_TEXTURE);
			glPopMatrix();
			glPopAttrib();
			glMatrixMode(mode);
			if (active_texture)
				active_texture(texture);
			if (program)
				use_program(program);
			++frames_drawn;
		}

		BOOL WINAPI SwapBuffersDetour(HDC dc)
		{
			// The picture of the frame is ready here, with the game's menus.
			if (usable && !drawing && window && wglGetCurrentContext()) {
				drawing = true;
				TakeWindow(WindowFromDC(dc));
				if (window->IsOpen())
					Draw();
				drawing = false;
			}
			return next_wglSwapBuffers(dc);
		}
	}

	void UpdateScreen(bool enabled, bool in_map)
	{
		map_running = in_map;
		usable = enabled && !in_map && next_wglSwapBuffers;
		if (!usable)
			window->Close();
		if (!enabled) {
			ReleaseWindow();
			return;
		}
		if (hook_tried)
			return;
		hook_tried = true;
		const auto library = GetModuleHandleA("opengl32.dll");
		const auto target = library ? reinterpret_cast<void*>(GetProcAddress(library, "wglSwapBuffers")) : nullptr;
		if (!target || !api->hook(plugin, target, reinterpret_cast<void*>(SwapBuffersDetour), reinterpret_cast<void**>(&next_wglSwapBuffers))) {
			next_wglSwapBuffers = nullptr;
			Say("The plugin's own console can't be drawn here. It needs the game's OpenGL mode.\n");
		}
	}

	void StopScreen()
	{
		usable = false;
		window->Close();
		ReleaseWindow();
		if (font.context && font.context == wglGetCurrentContext())
			glDeleteTextures(1, &FONT_TEXTURE);
	}

	bool ToggleWindow()
	{
		if (window->IsOpen())
			window->Close();
		else if (usable)
			window->Open();
		else
			return false;
		return true;
	}

	void PrintScreenStatus()
	{
		Say(std::string("Own console: drawing ") + (next_wglSwapBuffers ? "ready" : "not ready") + ", window "
			+ (game_window ? "found" : "not found") + ", map " + (map_running ? "running" : "not running") + ". Frames drawn: "
			+ std::to_string(frames_drawn) + ", messages: " + std::to_string(messages_seen) + ", letters of " + std::to_string(font.width)
			+ "x" + std::to_string(font.height) + ", game version " + std::to_string(api->build_number(plugin)) + ".\n");
	}
	#else
	void UpdateScreen(bool, bool) {}
	void StopScreen() {}
	bool ToggleWindow() { return false; }
	void PrintScreenStatus() { Say("The plugin's own console is only for Windows.\n"); }
	#endif
}
