#include "input.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <iterator>
#include <map>
#include <set>
#include <utility>

#include "HLSDK/public/keydefs.h"

#include "draw.hpp"
#include "pages.hpp"
#include "pick.hpp"
#include "typing.hpp"

#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#endif

namespace hli::input
{
	namespace
	{
		void (__cdecl* next_Key_Event)(int, int);
		int (__cdecl* next_HUD_Key_Event)(int, int, const char*);
		void (__cdecl* next_HUD_VidInit)();
		const char COMMAND[] = "hli_menu";
		constexpr double SAME_MOMENT = 0.5;

		int opened_with = 0; // The key that opened the menu.
		int last_key = 0; // The last one that the game got, which may have been for that.
		double last_key_time = -100;
		int frames_without_hud = 0;

		int pointer_key = 0; // The player holds it to use the menu, or a right click kept the pointer after that.
		bool pointer_down = false, pointer_stays = false;
		bool kept_on = false; // With hli_menu_keep_pointer, the key turns it on and off instead.
		bool picking = false, reopens = false; // The menu was open before that.
		// The game shouldn't see that these are released.
		std::set<int> taken;
		std::map<int, double> pressed; // When, for keys that are held down.
		bool shift = false;

		bool had_pointer = false; // HasMouse() at the last change.
		bool told_open = false; // What the plugin system was told about the menu.
		bool no_pointer = false; // It couldn't be shown, for example while a level loads.

		// Keys.

		bool ConsoleOpen()
		{
			const auto client = Client();
			return client && client->Con_IsVisible();
		}

		// The player has the pointer because of its key, or because it stays.
		bool PointerKept()
		{
			return pointer_key || kept_on;
		}

		bool HasMouse()
		{
			return picking || (menu.IsOpen() && (PointerKept() || !menu.HasPointerKey()));
		}

		// Tells the plugin system that the full menu opens or closes. It then shows the bar for switching menus, and only keeps
		// one menu open. Returns false if the menu can't be open now.
		bool TellMenu(bool open)
		{
			if (open == told_open)
				return true;
			if (!api->menu_open(plugin, open) && open)
				return false;
			told_open = open;
			return true;
		}

		// Reads where the shared pointer is, if this plugin has it.
		void SyncPointer()
		{
			float x, y;
			if (had_pointer && api->menu_mouse(plugin, &x, &y))
				menu.MoveTo(x, y);
		}

		// Takes the shared pointer, which also closes the menu of another plugin, or gives it back. Only when something
		// changes, so that this doesn't take it back from a menu that was opened after this one.
		void UpdatePointer()
		{
			const bool has = HasMouse();
			if (has == had_pointer && !(has && no_pointer))
				return;
			had_pointer = has;
			no_pointer = false;
			if (has) {
				no_pointer = !api->mouse_show(plugin, 0); // With the speed of all menus.
			} else {
				api->mouse_hide(plugin);
				pick::Reset();
			}
			menu.Point(has);
			SyncPointer();
		}

		void StopPointer()
		{
			pointer_key = 0;
			pointer_stays = kept_on = false;
			UpdatePointer();
		}

		void KeepPointer(bool on)
		{
			StopPointer();
			kept_on = on;
			UpdatePointer();
		}

		// Returns false if the key isn't for that.
		bool PressPointer(int key)
		{
			if (!menu.IsPointerKey(key))
				return false;
			// The system repeats keys that are held down.
			if (std::exchange(pointer_down, true))
				return true;
			if (On(cvars.menu_keep_pointer)) {
				KeepPointer(!kept_on);
				return true;
			}
			if (pointer_stays) {
				StopPointer();
				return true;
			}
			pointer_key = key;
			UpdatePointer();
			return true;
		}

		bool IsMouseButton(int key)
		{
			return (key >= K_MOUSE1 && key < K_MOUSE1 + 5) || key == K_MWHEELUP || key == K_MWHEELDOWN;
		}

		bool OpenMenu()
		{
			if (Map().empty()) {
				Print("Load a map first.");
				return false;
			}
			if (KeysOff() || Hidden()) {
				Print(KeysOff() ? "The menu needs the keybinds of plugins. Turn them on with bxt_plugins_keys 1."
					: "The plugin is hidden. Show it with bxt_plugins_hud hlinspect 1, or with bxt_plugins_hud all 1 if all plugins are hidden.");
				return false;
			}
			const bool console = ConsoleOpen();
			if (console)
				Print("Close the console to use the menu. To open it with a key: bind F9 hli_menu");
			// The same key also closes it. A mouse button is more likely a click, for example in the Plugins menu.
			opened_with = !console && Now() - last_key_time < SAME_MOMENT && !IsMouseButton(last_key) ? last_key : 0;
			// Opening always tells the plugin system and takes the pointer, whatever happened before.
			told_open = had_pointer = false;
			// Before the pointer is taken, which only an open menu can take from another one.
			if (!TellMenu(true)) {
				Print("The menu can't be opened now.");
				return false;
			}
			frames_without_hud = 0;
			picking = false;
			menu.Open();
			kept_on = On(cvars.menu_keep_pointer);
			UpdatePointer();
			return true;
		}

		void CloseMenu()
		{
			menu.Close();
			TellMenu(false);
			if (!picking)
				StopPointer();
		}

		void StopPicking()
		{
			if (!std::exchange(picking, false))
				return;
			StopPointer();
			if (std::exchange(reopens, false)) {
				const auto same = opened_with;
				OpenMenu();
				opened_with = same;
			}
		}

		void ClickInLevel()
		{
			const auto monster = pick::Chosen();
			if (!monster)
				return;
			Track(*monster, true);
			// While picking, the player can take more of them.
			if (picking)
				return;
			menu.ShowTab(0);
			pages::Select(*monster);
			menu.ShowSelected();
		}

		// Returns false if there's nothing for it.
		bool RightClickInLevel()
		{
			const auto monster = pick::Chosen();
			const auto now = monster ? Again(*monster) : std::nullopt;
			if (!now || !now->tracked)
				return false;
			Track(*now, false);
			return true;
		}

		bool RightClick()
		{
			return menu.PointsBeside() ? RightClickInLevel() : menu.RightClick();
		}

		// The keys that the player moves with. While a demo plays, they do nothing.
		const char* const WALKING[] = { "+forward", "+back", "+moveleft", "+moveright", "+moveup", "+movedown", "+left", "+right", "+jump",
			"+duck", "+speed", "+strafe" };

		bool IsForWalking(const std::string& binding)
		{
			return !InDemo() && std::find(std::begin(WALKING), std::end(WALKING), binding) != std::end(WALKING);
		}

		std::string KeyFor(const char* command)
		{
			const auto client = Client();
			const auto key = client ? client->Key_LookupBinding(command) : nullptr;
			return key ? key : "";
		}

		bool Closes(int key)
		{
			return key == opened_with || menu.Is(key, Action::OPEN);
		}

		// For a key that is the menu's.
		void Give(int key)
		{
			const bool wheel = key == K_MWHEELUP || key == K_MWHEELDOWN;
			if (menu.PointsBeside() && wheel) {
				pick::Step(key == K_MWHEELUP ? -1 : 1);
			} else if (menu.PointsBeside() && key == K_MOUSE1 && !menu.ChoosingKey()) {
				ClickInLevel();
			} else if (key == K_MOUSE1 + 1 && !menu.Typing()) {
				RightClick();
			} else if (Closes(key) && !menu.Typing()) {
				CloseMenu();
			} else {
				menu.KeyDown(key, shift);
				// A button can also have closed it.
				if (!menu.IsOpen())
					CloseMenu();
			}
		}

		bool ForMenu(int key)
		{
			// Names and new keys can have any key.
			return menu.IsOpen() && (menu.Typing() || !menu.HasPointerKey() || (PointerKept() && IsFixed(key)));
		}

		void Release(int key)
		{
			menu.KeyUp(key);
			pressed.erase(key);
			if (!menu.IsPointerKey(key) && key != pointer_key)
				return;
			pointer_down = false;
			if (!pointer_stays && pointer_key)
				StopPointer();
		}

		// The system repeats keys that are held down, which is only useful for moving in the menu and for typing.
		bool Repeated(int key)
		{
			constexpr double LONGEST_REPEAT = 1;
			const double now = Now();
			const auto before = pressed.find(key);
			const bool repeated = before != pressed.end() && now - before->second < LONGEST_REPEAT;
			pressed[key] = now;
			const bool moves = IsFixed(key) && key != K_ENTER && key != K_KP_ENTER && key != K_ESCAPE && key != K_MOUSE1;
			return repeated && !moves && (!menu.Typing() || key == K_ESCAPE);
		}

		// What a key does while the game has the keys. Returns false if it's for the game.
		bool PressInGame(int key, const std::string& binding)
		{
			if (Map().empty())
				return false;
			if (picking) {
				if (key == K_MOUSE1)
					ClickInLevel();
				else if (key == K_ESCAPE || (key == K_MOUSE1 + 1 && !RightClickInLevel()))
					StopPicking();
				else if (key == K_MWHEELUP || key == K_MWHEELDOWN)
					pick::Step(key == K_MWHEELUP ? -1 : 1);
				else
					return menu.IsPointerKey(key);
				return true;
			}
			if (menu.Is(key, Action::OPEN) && !Repeated(key)) {
				last_key = key;
				last_key_time = Now();
				ToggleMenu();
				return true;
			}
			if (!menu.IsOpen())
				return false;
			// The bind for the command closes it like every other time.
			if (binding == COMMAND)
				return false;
			if (PressPointer(key))
				return true;
			if (key == K_MOUSE1 + 1 && HasMouse()) {
				// Where there's nothing for it, it keeps the pointer.
				if (!RightClick())
					pointer_stays = pointer_key != 0;
				return true;
			}
			// In a demo, the keys work without the pointer, but not the ones that are for what it points at.
			if ((!PointerKept() && (!InDemo() || IsFixed(key))) || IsForWalking(binding) || !menu.Uses(key) || Repeated(key))
				return false;
			Give(key);
			return true;
		}

		// Returns whether the game shouldn't get the key.
		bool Take(int key, int down)
		{
			if (key == K_SHIFT)
				shift = down != 0;
			if (!down) {
				Release(key);
				return taken.erase(key) != 0;
			}
			if (ConsoleOpen())
				return false;
			if (key == K_ESCAPE && (picking || (pointer_stays && !menu.Typing()))) {
				picking ? StopPicking() : StopPointer();
				taken.insert(key);
				// While it's held, the menu that comes back shouldn't close.
				pressed[key] = Now();
				return true;
			}
			// The system repeats Esc if it's still held after it did something here.
			if (key == K_ESCAPE && !ForMenu(key) && taken.count(key) && Repeated(key))
				return true;
			// The engine would open its own menu with this.
			if (key == K_ESCAPE && menu.IsOpen() && !ForMenu(key)) {
				CloseMenu();
				taken.insert(key);
				return true;
			}
			if (ForMenu(key)) {
				if (key == '`' || key == '~') {
					CloseMenu();
					return false;
				}
				taken.insert(key);
				// The pointer is also useful while the player types, but not with a key that is a letter.
				if (menu.Typing() && !menu.ChoosingKey() && (key < ' ' || key >= K_BACKSPACE) && PressPointer(key))
					return true;
				if (!Repeated(key))
					Give(key);
				return true;
			}
			// While a demo plays, the engine opens its own menu for every key instead of telling the game about it.
			if (InDemo()) {
				const bool bound = SameName(KeyName(key), KeyFor(COMMAND)) && !KeyName(key).empty();
				if (bound && !Repeated(key)) {
					last_key = key;
					last_key_time = Now();
					ToggleMenu();
				}
				if (bound || PressInGame(key, "")) {
					taken.insert(key);
					return true;
				}
			}
			last_key = key;
			last_key_time = Now();
			// If the menu had this key before and nobody saw that it's up, the game still has to see that after this one.
			taken.erase(key);
			return false;
		}

		void __cdecl Key_Event(int key, int down)
		{
			// The menu is closed while the keybinds are off, but it can still have keys that aren't up yet.
			if ((!down || !KeysOff()) && Take(key, down))
				return;
			next_Key_Event(key, down);
		}

		// The engine only gives keys to the game when there's no console or menu.
		int __cdecl HUD_Key_Event(int down, int key, const char* binding)
		{
			if (down && !KeysOff() && PressInGame(key, binding ? binding : ""))
				return 0;
			return next_HUD_Key_Event(down, key, binding);
		}

		// Drawing.

		// The font of the game only has the letters of Western Europe.
		std::string FontText(const std::string& text)
		{
			std::string out;
			for (size_t i = 0; i < text.size();) {
				const auto first = static_cast<unsigned char>(text[i]);
				size_t end = i + 1;
				if (first >= 0xC0)
					while (end < text.size() && (static_cast<unsigned char>(text[end]) & 0xC0) == 0x80)
						++end;
				if (end == i + 1)
					out += text[i];
				else if (first < 0xC4)
					out += static_cast<char>((first << 6) | (static_cast<unsigned char>(text[i + 1]) & 0x3F));
				else
					out += '?';
				i = end;
			}
			return out;
		}

		// The menu, with the shared look of the menus of plugins. Its places are in the units of that.
		struct MenuCanvas : Canvas
		{
			explicit MenuCanvas(const bxt_menu_look& look)
			{
				width = static_cast<int>(look.width);
				height = static_cast<int>(look.height);
				// The same heights as in the Plugins menu.
				line = 18 + std::max(static_cast<int>(std::lround((look.text_size - 13) * 1.4f)), 0);
				row = std::max(static_cast<int>(look.row_height), line + 2);
				top = static_cast<int>(std::ceil(look.top));
				const auto color = [](const float* from) { return Color{ from[0], from[1], from[2], from[3] }; };
				ACCENT = color(look.accent);
				BACKGROUND = color(look.background);
				TITLE = color(look.title);
				CONTROL = color(look.control);
				WHITE = color(look.text);
				GRAY = color(look.gray_text);
				BORDER = color(look.border);
				DIVIDER = color(look.divider);
				const auto mix = [](const Color& from, const Color& to, float part) {
					return Color{ from.r + (to.r - from.r) * part, from.g + (to.g - from.g) * part, from.b + (to.b - from.b) * part, 1 };
				};
				HOVER = mix(BACKGROUND, CONTROL, 0.5f);
				BUTTON_HOVER = mix(CONTROL, WHITE, 0.12f);
				SELECTED = mix(BACKGROUND, ACCENT, 0.235f);
				TAB = mix(BACKGROUND, ACCENT, 0.18f);
				CATEGORY = mix(BACKGROUND, ACCENT, 0.15f);
			}

			void Fill(const Area& area, const Color& color, int radius) override
			{
				api->menu_fill(plugin, F(area.x), F(area.y), F(area.width), F(area.height), &color.r, F(radius));
			}

			void Border(const Area& area, const Color& color, int radius) override
			{
				api->menu_border(plugin, F(area.x), F(area.y), F(area.width), F(area.height), &color.r, F(radius));
			}

			void Text(int x, int y, const std::string& text, const Color& color, bool bold) override
			{
				// The menu has already cut it to its room.
				if (!text.empty())
					api->menu_text(plugin, F(x), F(y), F(TextWidth(text, bold) + 2), F(line), text.c_str(), &color.r,
						bold ? BXT_FONT_BOLD : BXT_FONT_NORMAL, BXT_ALIGN_LEFT);
			}

			int TextWidth(const std::string& text, bool bold) override
			{
				return static_cast<int>(std::ceil(api->menu_text_width(plugin, text.c_str(), bold ? BXT_FONT_BOLD : BXT_FONT_NORMAL)));
			}

			void SmallText(int x, int y, const std::string& text, const Color& color) override
			{
				if (!text.empty())
					api->menu_text(plugin, F(x), F(y), F(SmallTextWidth(text) + 2), F(line), text.c_str(), &color.r, BXT_FONT_SMALL, BXT_ALIGN_LEFT);
			}

			int SmallTextWidth(const std::string& text) override
			{
				return static_cast<int>(std::ceil(api->menu_text_width(plugin, text.c_str(), BXT_FONT_SMALL)));
			}

			void Circle(int x, int y, int diameter, const Color& color) override
			{
				api->menu_circle(plugin, F(x), F(y), F(diameter), &color.r);
			}

			void CloseIcon(const Area& area, const Color& color) override
			{
				api->menu_icon(plugin, F(area.x), F(area.y), F(area.width), F(area.height), BXT_ICON_CLOSE, &color.r);
			}

			static float F(int value) { return static_cast<float>(value); }
		};

		struct GameCanvas : Canvas
		{
			explicit GameCanvas(const bxt_screen& screen)
			{
				width = screen.width;
				height = screen.height;
				line = std::max(screen.line_height, 8);
			}

			void Fill(const Area& area, const Color& color, int) override
			{
				FillRectangle(area, color);
			}

			void Text(int x, int y, const std::string& text, const Color& color, bool) override
			{
				if (!text.empty())
					api->draw_text(plugin, x, y, FontText(text).c_str(), &color.r);
			}

			int TextWidth(const std::string& text, bool) override
			{
				int length = 0, height = 0;
				if (const auto client = Client())
					client->pfnDrawConsoleStringLen(FontText(text).c_str(), &length, &height);
				return length;
			}
		};

		// The screen in the units of the menu.
		void UseMenuScreen()
		{
			const auto look = Look();
			menu.SetScreen(static_cast<int>(look.width), static_cast<int>(look.height));
		}

		void __cdecl HUD_VidInit()
		{
			// A new map or a loaded save, where the player has to be able to move.
			reopens = false;
			StopPicking();
			pick::Reset();
			if (!InDemo() && !menu.HasPointerKey())
				CloseMenu();
			next_HUD_VidInit();
		}
	}

	void DrawOverlay()
	{
		frames_without_hud = 0;
		if (!Hidden() && (menu.IsOpen() || picking)) {
			SyncPointer();
			bxt_screen screen;
			api->screen(plugin, &screen);
			GameCanvas canvas(screen);
			// This is in the pixels of the HUD, where the level is.
			int x, y;
			if (menu.PointsBeside() && api->mouse_position(plugin, &x, &y))
				pick::Draw(canvas, static_cast<float>(x), static_cast<float>(y));
			if (picking) {
				const std::string text = "Click monsters to track them, and right click them to stop that. The mouse wheel goes to the next one. Esc ends this.";
				canvas.Text((canvas.width - canvas.TextWidth(text, false)) / 2, canvas.height / 6, text, ACCENT, false);
			}
			if (menu.IsOpen() && api->menu_begin(plugin)) {
				MenuCanvas window(Look());
				menu.Draw(window);
				api->menu_end(plugin);
			}
		}
		pick::EndFrame();
	}

	void Key(const std::string& name)
	{
		// The engine's letters are the small ones.
		int code = name.size() == 1 ? static_cast<unsigned char>(name[0]) : 0;
		for (int key = 1; key < 256 && !code; ++key)
			if (SameName(KeyName(key), name))
				code = key;
		if (!code)
			return;
		const bool down = api->key_down(plugin) != 0;
		SyncPointer();
		if (down && KeysOff())
			return;
		bool take = Take(code, down);
		// The game never gets the mouse buttons and the wheel while the pointer is out, so this is the only place for them.
		if (!take && down && IsMouseButton(code))
			take = PressInGame(code, "");
		// The key for the pointer also has to reach the functions that see it being released.
		if (take && !menu.IsPointerKey(code))
			api->keep_key(plugin);
		// Without the pointer, this key isn't seen being released. The plugin system then stops its repeats itself.
		if (down && !had_pointer)
			pressed.erase(code);
	}

	void PointerLost()
	{
		had_pointer = no_pointer = false;
		pointer_down = false;
		pressed.clear();
		menu.Point(false);
		pick::Reset();
		// The plugin system doesn't count the menu as open anymore.
		TellMenu(false);
		// A level that ends takes it too, and then the menu takes it again in the next one.
		if (Map().empty())
			return;
		picking = reopens = false;
		menu.Close();
		pointer_key = 0;
		pointer_stays = kept_on = false;
	}

	bool Hook()
	{
		const struct { const char* name; void* detour; void** next; } FUNCTIONS[] = {
			{ "engine:Key_Event", reinterpret_cast<void*>(Key_Event), reinterpret_cast<void**>(&next_Key_Event) },
			{ "client:HUD_Key_Event", reinterpret_cast<void*>(HUD_Key_Event), reinterpret_cast<void**>(&next_HUD_Key_Event) },
			{ "client:HUD_VidInit", reinterpret_cast<void*>(HUD_VidInit), reinterpret_cast<void**>(&next_HUD_VidInit) },
		};
		for (const auto& function : FUNCTIONS)
			if (!api->hook_bxt(plugin, function.name, function.detour, function.next)) {
				Print(std::string("This version of Bunnymod XT doesn't have ") + function.name + ", which hlinspect needs.");
				return false;
			}
		StartTyping([](const std::string& text) {
			// From now on, keys don't type by their place on a US keyboard.
			menu.system_typing = true;
			if (menu.IsOpen() && menu.Typing() && !menu.ChoosingKey() && !ConsoleOpen())
				menu.TypeText(text);
		});
		return true;
	}

	void StopHooks()
	{
		StopTyping();
	}

	void ToggleMenu()
	{
		reopens = false;
		if (picking)
			StopPicking();
		else if (menu.IsOpen())
			CloseMenu();
		else
			OpenMenu();
	}

	std::string StartPicking()
	{
		if (picking) {
			StopPicking();
			return "";
		}
		if (Map().empty())
			return "Load a map first.";
		if (KeysOff() || Hidden())
			return "This doesn't work while the plugin is hidden or the keybinds of plugins are off.";
		const auto problem = Problem();
		if (!problem.empty())
			return problem;
		reopens = menu.IsOpen();
		menu.Close();
		TellMenu(false); // Picking is in the level, without the menu.
		pointer_key = 0;
		pointer_stays = kept_on = false;
		picking = true;
		UseMenuScreen();
		pick::Reset();
		// A pointer that is shown again is in the middle.
		api->mouse_hide(plugin);
		had_pointer = false;
		UpdatePointer();
		return "";
	}

	bool PointerOut()
	{
		return HasMouse() && menu.PointsBeside();
	}

	std::vector<std::string> PlayerKeys()
	{
		std::vector<std::string> keys;
		if (!InDemo())
			for (const auto command : WALKING) {
				const auto key = KeyFor(command);
				if (!key.empty())
					keys.push_back(key);
			}
		return keys;
	}

	void Frame()
	{
		if ((KeysOff() || Hidden()) && (menu.IsOpen() || picking)) {
			picking = reopens = false;
			CloseMenu();
		}
		static bool keeps = false;
		if (On(cvars.menu_keep_pointer) != keeps) {
			keeps = !keeps;
			if (menu.IsOpen())
				KeepPointer(keeps);
		}
		// After a level change the menu is still here, and the plugin system has to be told again.
		if (menu.IsOpen() && !told_open && !Map().empty())
			TellMenu(true);
		// Taken away without telling, so it has to be taken again. A menu that takes it does tell, and before this.
		float x, y;
		if (had_pointer && !no_pointer && !api->menu_mouse(plugin, &x, &y))
			had_pointer = false;
		// The player chose another key for it.
		if (pointer_key && !menu.IsPointerKey(pointer_key))
			StopPointer();
		UpdatePointer();
		SyncPointer();
		// Without a HUD, for example in the main menu, it can't have the keys. Demos also have none while they load the next level,
		// but then it stays.
		constexpr int LONGEST = 30;
		if ((menu.IsOpen() || picking) && !InDemo() && ++frames_without_hud > LONGEST) {
			picking = reopens = false;
			CloseMenu();
		}
	}
}
