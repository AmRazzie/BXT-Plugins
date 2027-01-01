#include "input.hpp"

#include <algorithm>
#include <cctype>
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
		void (__cdecl* next_HUD_Init)();
		void (__cdecl* next_HUD_VidInit)();
		void (__cdecl* next_HUD_Redraw)(float, int);
		void (__cdecl* original_CreateMove)(float, usercmd_t*, int);
		void* create_move = nullptr; // The function that is hooked for that.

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

		bool mouse_started = false, turned_by_engine = false;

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

		void UpdatePointer()
		{
			const bool has = HasMouse();
			static bool had = false;
			if (has == std::exchange(had, has))
				return;
			mouse_started = false;
			menu.Point(has);
			if (!has)
				pick::Reset();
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
			// The same key also closes it.
			opened_with = !console && Now() - last_key_time < SAME_MOMENT ? last_key : 0;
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
			if (key == K_ESCAPE && !ForMenu(key) && taken.count(key))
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

		// The mouse. The game turns the player with it, in many different ways, so this lets it turn from straight ahead and looks
		// how far it got. That also has the player's sensitivity in it.

		cvar_t* FindVariable(const char* name)
		{
			const auto client = Client();
			return client && client->pfnGetCvarPointer ? client->pfnGetCvarPointer(name) : nullptr;
		}

		// Without mouse look, the game uses the mouse to walk instead of looking up and down, so it's always on for the time of this.
		struct MouseLook
		{
			struct Button
			{
				int down[2], state;
			};

			Button* button = nullptr;
			int old = 0;

			MouseLook()
			{
				if (const auto find = reinterpret_cast<Button* (__cdecl*)(const char*)>(api->symbol(plugin, "client", "KB_Find")))
					button = find("in_mlook");
				if (button)
					old = std::exchange(button->state, button->state | 1);
			}

			~MouseLook()
			{
				if (button)
					button->state = old;
			}
		};

		// With +strafe, the game walks with the mouse instead of turning. A demo can also have that from the player who recorded it.
		// These make the mouse so strong that it's easy to see in the movement, and then how far it went.
		struct MouseWalk
		{
			static constexpr float STRENGTH = 10000000, LEAST = 100000;

			struct Variable
			{
				cvar_t* cvar;
				float old;

				Variable(const char* name, float value)
					: cvar(FindVariable(name)), old(cvar ? cvar->value : 0)
				{
					if (cvar)
						cvar->value = value;
				}

				~Variable()
				{
					if (cvar)
						cvar->value = old;
				}
			};

			const Variable side{ "m_side", STRENGTH }, forward{ "m_forward", STRENGTH }, strafe{ "lookstrafe", 0 };

			// Returns false if the mouse didn't do this.
			bool Read(const usercmd_t& cmd, float& x, float& y) const
			{
				const auto moved = [](const Variable& variable, float movement) {
					return variable.cvar && std::abs(movement) > LEAST ? movement / STRENGTH : 0;
				};
				x = moved(side, cmd.sidemove);
				// In noclip, the mouse goes up and down instead.
				y = -moved(forward, cmd.forwardmove) - moved(forward, cmd.upmove);
				return x != 0 || y != 0;
			}
		};

		float Setting(const char* name)
		{
			return Client()->pfnGetCvarFloat(const_cast<char*>(name));
		}

		// How far the mouse moved, in its own steps times the sensitivity. The player's angles stay as they are.
		void ReadMouse(cl_enginefunc_t& client, float frame_time, usercmd_t* cmd, float& right, float& down)
		{
			float player[3], turned[3] = {};
			client.GetViewAngles(player);
			client.SetViewAngles(turned);
			float x = 0, y = 0;
			bool walked;
			{
				const MouseLook look;
				const MouseWalk walk;
				original_CreateMove(frame_time, cmd, 1);
				walked = walk.Read(*cmd, x, y);
			}
			client.GetViewAngles(turned);
			client.SetViewAngles(player);
			std::copy(player, player + 3, &cmd->viewangles[0]);
			if (walked) {
				// The mouse doesn't move anymore, so this is only the player's keys.
				usercmd_t keys = {};
				original_CreateMove(0, &keys, 1);
				client.SetViewAngles(player);
				cmd->forwardmove = keys.forwardmove;
				cmd->sidemove = keys.sidemove;
				cmd->upmove = keys.upmove;
				right = x;
				down = y;
				return;
			}
			const float yaw = Setting("m_yaw"), pitch = Setting("m_pitch");
			right = yaw != 0 ? -std::remainder(turned[1], 360.0f) / yaw : 0;
			down = pitch != 0 ? turned[0] / pitch : 0;
		}

		void MovePointer(float right, float down)
		{
			// Without the sensitivity, so that the pointer is the same for everyone.
			const float sensitivity = Setting("sensitivity"), speed = Number(cvars.menu_speed, 0.05f, 20);
			if (sensitivity > 0)
				menu.MoveMouse(right / sensitivity * speed, down / sensitivity * speed);
		}

		void __cdecl CL_CreateMove(float frame_time, usercmd_t* cmd, int active)
		{
			const auto client = Client();
			if (!active || !client || !HasMouse()) {
				original_CreateMove(frame_time, cmd, active);
				return;
			}
			float right, down;
			ReadMouse(*client, frame_time, cmd, right, down);
			turned_by_engine = InDemo();
			MovePointer(right, down);
		}

		// Gets how far the mouse moved since the last call, in pixels, and moves the pointer of Windows back to the middle of the
		// window. Returns false if the player uses another window.
		bool MoveSystemPointer(int middle_x, int middle_y, int& x, int& y)
		{
#ifdef _WIN32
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
#else
			return false;
#endif
		}

		// Not every engine asks for the player's movement while a demo plays, so this does. Some versions of the game don't use the
		// mouse in demos either.
		void MovePointerInDemo()
		{
			static enum { UNKNOWN, GAME, OWN } mouse = UNKNOWN;
			const auto client = Client();
			if (!client || !InDemo() || !HasMouse() || ConsoleOpen() || std::exchange(turned_by_engine, false)) {
				mouse_started = false;
				return;
			}
			float right = 0, down = 0;
			if (original_CreateMove) {
				usercmd_t unused = {};
				ReadMouse(*client, 0, &unused, right, down);
			}
			if (mouse == UNKNOWN && (right != 0 || down != 0))
				mouse = GAME;
			if (mouse == GAME) {
				MovePointer(right, down);
				return;
			}
			int x = 0, y = 0;
			if (!MoveSystemPointer(client->GetWindowCenterX(), client->GetWindowCenterY(), x, y)) {
				mouse_started = false;
				return;
			}
			// The first time only puts the pointer in the middle. The game can also move it, to a slightly different place. That
			// looks like the mouse moves by the same distance in every frame, so this finds it and takes it away.
			static int last_x = 0, last_y = 0, still_x = 0, still_y = 0;
			static double since = 0;
			constexpr double LONG_ENOUGH = 0.25;
			if (!std::exchange(mouse_started, true)) {
				last_x = last_y = still_x = still_y = 0;
				since = Now();
				return;
			}
			if (x != last_x || y != last_y) {
				last_x = x;
				last_y = y;
				since = Now();
			} else if (Now() - since >= LONG_ENOUGH) {
				still_x = x;
				still_y = y;
			}
			if (x == still_x && y == still_y)
				return;
			mouse = OWN;
			const float speed = Number(cvars.menu_speed, 0.05f, 20);
			menu.MoveMouse((x - still_x) * speed, (y - still_y) * speed);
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

		struct GameCanvas : Canvas
		{
			explicit GameCanvas(const bxt_screen& screen)
			{
				width = screen.width;
				height = screen.height;
				line = std::max(screen.line_height, 8);
			}

			void Fill(const Area& area, const Color& color) override
			{
				FillRectangle(area, color);
			}

			void Text(int x, int y, const std::string& text, const Color& color) override
			{
				if (!text.empty())
					api->draw_text(plugin, x, y, FontText(text).c_str(), &color.r);
			}

			int TextWidth(const std::string& text) override
			{
				int length = 0, height = 0;
				if (const auto client = Client())
					client->pfnDrawConsoleStringLen(FontText(text).c_str(), &length, &height);
				return length;
			}
		};

		void DrawOverlay()
		{
			frames_without_hud = 0;
			if (!Hidden() && (menu.IsOpen() || picking)) {
				bxt_screen screen;
				api->screen(plugin, &screen);
				GameCanvas canvas(screen);
				menu.SetScreen(canvas.width, canvas.height);
				if (menu.PointsBeside()) {
					float x, y;
					menu.PointerPlace(x, y);
					pick::Draw(canvas, x, y);
				}
				if (picking) {
					const std::string text = "Click monsters to track them, and right click them to stop that. The mouse wheel goes to the next one. Esc ends this.";
					canvas.Text((canvas.width - canvas.TextWidth(text)) / 2, canvas.height / 6, text, ACCENT);
				}
				menu.Draw(canvas);
				menu.DrawPointer(canvas);
			}
			pick::EndFrame();
		}

		// This is in front of what everything else draws on the HUD.
		void __cdecl HUD_Redraw(float time, int intermission)
		{
			next_HUD_Redraw(time, intermission);
			DrawOverlay();
		}

		void HookMouse()
		{
			const auto target = api->symbol(plugin, "client", "CL_CreateMove");
			if (!target || target == create_move)
				return;
			create_move = target;
			if (!api->hook(plugin, target, reinterpret_cast<void*>(CL_CreateMove), reinterpret_cast<void**>(&original_CreateMove)))
				original_CreateMove = nullptr;
		}

		void __cdecl HUD_Init()
		{
			// The game can load its client library again.
			if (create_move)
				api->unhook(plugin, create_move);
			create_move = nullptr;
			original_CreateMove = nullptr;
			HookMouse();
			next_HUD_Init();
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

	bool Hook()
	{
		const struct { const char* name; void* detour; void** next; } FUNCTIONS[] = {
			{ "engine:Key_Event", reinterpret_cast<void*>(Key_Event), reinterpret_cast<void**>(&next_Key_Event) },
			{ "client:HUD_Key_Event", reinterpret_cast<void*>(HUD_Key_Event), reinterpret_cast<void**>(&next_HUD_Key_Event) },
			{ "client:HUD_Init", reinterpret_cast<void*>(HUD_Init), reinterpret_cast<void**>(&next_HUD_Init) },
			{ "client:HUD_VidInit", reinterpret_cast<void*>(HUD_VidInit), reinterpret_cast<void**>(&next_HUD_VidInit) },
			{ "client:HUD_Redraw", reinterpret_cast<void*>(HUD_Redraw), reinterpret_cast<void**>(&next_HUD_Redraw) },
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
		pointer_key = 0;
		pointer_stays = kept_on = false;
		picking = true;
		bxt_screen screen;
		api->screen(plugin, &screen);
		menu.SetScreen(screen.width, screen.height);
		menu.PutPointer(screen.width / 2.0f, screen.height / 2.0f);
		pick::Reset();
		UpdatePointer();
		menu.Point(true);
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
		HookMouse();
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
		// The player chose another key for it.
		if (pointer_key && !menu.IsPointerKey(pointer_key))
			StopPointer();
		UpdatePointer();
		// Without a HUD, for example in the main menu, it can't have the keys. Demos also have none while they load the next level,
		// but then it stays.
		constexpr int LONGEST = 30;
		if ((menu.IsOpen() || picking) && !InDemo() && ++frames_without_hud > LONGEST) {
			picking = reopens = false;
			CloseMenu();
		}
		MovePointerInDemo();
	}
}
