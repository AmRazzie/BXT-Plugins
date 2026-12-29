#include "HLSDK/public/keydefs.h"
#include "keys.hpp"

#include <cctype>
#include <map>
#include <set>
#include <utility>

#include "game_menu.hpp"
#include "scene.hpp"

namespace camera
{
	bool ever_got_key = false;

	namespace
	{
		void (__cdecl* next_Key_Event)(int, int);
		int (__cdecl* next_HUD_Key_Event)(int, int, const char*);

		constexpr int ESCAPE = 27, CONSOLE = '`';
		bool game_got_key = false;

		// The command of a key that moves the camera, for engines that don't tell the game about keys.
		std::string Movement(int key)
		{
			static const std::map<int, std::string> names = {
				{ ' ', "SPACE" }, { 128, "UPARROW" }, { 129, "DOWNARROW" }, { 130, "LEFTARROW" }, { 131, "RIGHTARROW" },
				{ 132, "ALT" }, { 133, "CTRL" }, { 134, "SHIFT" },
			};
			const auto it = names.find(key);
			const auto name = it != names.end() ? it->second : std::string(1, static_cast<char>(std::toupper(key & 0x7F)));
			const auto client = game->Client();
			for (const auto command : { "+forward", "+back", "+moveleft", "+moveright", "+jump", "+duck", "+speed" }) {
				std::string bound;
				if (const auto text = client ? client->Key_LookupBinding(command) : nullptr)
					bound = text;
				for (auto& letter : bound)
					letter = static_cast<char>(std::toupper(static_cast<unsigned char>(letter)));
				if (bound == name)
					return command;
			}
			return "";
		}

		bool IsMouseButton(int key)
		{
			constexpr int COUNT = 5;
			return key >= K_MOUSE1 && key < K_MOUSE1 + COUNT;
		}
		std::set<int> engine_holds; // The mouse buttons that are down for the engine.

		void EngineKey(int key, int down);

		// The engine's variable while it doesn't know about the demo that plays, and what it was before.
		int* hidden_demo = nullptr;
		int hidden_value = 0;

		// What a key does in the menu may need the demo, such as pausing it.
		template<typename T>
		bool WithDemo(const T& run)
		{
			if (!hidden_demo)
				return run();
			const auto variable = std::exchange(hidden_demo, nullptr);
			*variable = hidden_value;
			const bool result = run();
			// The key can also have stopped the demo.
			hidden_value = *variable;
			*variable = 0;
			hidden_demo = variable;
			return result;
		}

		// Without this, the engine opens the menu for every key while a demo plays. bxt_allow_keypresses_in_demo does
		// the same, but then the player would have to know about it.
		void __cdecl Key_Event(int key, int down)
		{
			// Also if the console was opened in the meantime.
			if (!down)
				control::held.erase(key);
			// The menu is closed while the keybinds are off, but it can still have keys that aren't up yet.
			if ((!down || !KeysOff()) && menu_keys::Take(key, down))
				return;
			// While a level loads, the engine can miss that a button is up. Then it ignores the next click, because it thinks that
			// the button is still held. Unlike other keys, the system never repeats these.
			if (IsMouseButton(key)) {
				const bool held = engine_holds.erase(key) != 0;
				if (down && held)
					EngineKey(key, 0);
				if (down)
					engine_holds.insert(key);
			}
			EngineKey(key, down);
		}

		void EngineKey(int key, int down)
		{
			const auto playing = static_cast<int*>(api->get_interface(plugin, "engine:demoplayback"));
			if (!playing || !*playing || !game->PlayingDemo()) {
				next_Key_Event(key, down);
				return;
			}
			hidden_value = *playing;
			*playing = 0;
			hidden_demo = playing;
			game_got_key = false;
			next_Key_Event(key, down);
			hidden_demo = nullptr;
			*playing = hidden_value;
			// The engine only gives keys to the game when there's no console or menu, and these two open or close them.
			if (down) {
				control::in_game = (game_got_key || !ever_got_key) && key != ESCAPE && key != CONSOLE;
				if (!ever_got_key)
					control::held[key] = Movement(key);
			}
		}

		int __cdecl HUD_Key_Event(int down, int key, const char* binding)
		{
			game_got_key = ever_got_key = true;
			if (down && KeysOff())
				return next_HUD_Key_Event(down, key, binding);
			// Only if Key_Event() wasn't found, or if this version of the game is wrong about the console.
			if (down && menu_keys::ForMenu(key)) {
				WithDemo([&] {
					menu_keys::Give(key, (binding && ClosesMenu(binding)) || menu_keys::Closes(key));
					return true;
				});
				return 0;
			}
			if (!down)
				menu_keys::Release(key);
			if (down && WithDemo([&] { return menu_keys::PressInGame(key, binding); }))
				return 0;
			if (down && binding && *binding)
				control::held[key] = binding;
			return next_HUD_Key_Event(down, key, binding);
		}
	}

	std::vector<Function> KeyFunctions()
	{
		return {
			FUNCTION("client", HUD_Key_Event, nullptr),
			FUNCTION("engine", Key_Event, "keys open the menu while a demo plays"),
		};
	}
}
