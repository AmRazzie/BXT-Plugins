# Making a DLL plugin

A DLL plugin is a folder with a 32-bit library: `plugin.dll` for Windows, or `plugin.so` for Linux. It can change anything in the game without a new version of Bunnymod XT. It can also crash the game, so make a [Luau plugin](luau-plugins.md) if that's enough for your idea.

The guide uses C++, but any language that can make a 32-bit DLL with C functions works. Libraries written in Go can't be unloaded, so the game has to be restarted to update them.

## Getting started

1. Copy [`examples/dll-example`](../examples/dll-example) to `plugins`, and give the folder a new name. It can have letters, digits, `-` and `_`.
2. Write the same name in `add_plugin` in its `CMakeLists.txt`.
3. Change the names of the commands and variables in `plugin.cpp`, because two plugins can't use the same ones.
4. Build it with Visual Studio 2022 and CMake:

   ```
   cmake -B build -A Win32
   cmake --build build --config Release
   ```

   On Linux, install `g++-multilib` and `libgl-dev:i386`, and run `cmake -B build -DCMAKE_BUILD_TYPE=Release` and `cmake --build build`.
5. Copy the plugin's folder from `build/bxt_plugins` to `bxt_plugins` next to `BunnymodXT-Plugin.dll`.
6. Run `bxt_plugins_enable 1` in the console, and then `bxt_plugins_load <name>`.

Windows doesn't let you replace a DLL that's in use, so run `bxt_plugins_reload <name>`, copy the new one, and then type `y` in the console.

If the plugin doesn't load, or crashes the game, the [Debugger](../plugins/Debugger) plugin says why. Its crash reports have the calls that led to the crash.

A folder can't have both `plugin.dll` and `main.lua`.

## The plugin

[`sdk/bxt_plugin.h`](../sdk/bxt_plugin.h) is everything that Bunnymod XT gives to plugins, with explanations. The library exports one function:

```cpp
#include <bxt_plugin.h>

static const bxt_api* api;

static void BXT_CALL draw(bxt_plugin* plugin, const char* text, void* user)
{
	api->draw_text(plugin, 10, 200, "Hello", NULL);
}

BXT_PLUGIN_EXPORT int BXT_CALL bxt_plugin_main(const bxt_api* bxt, bxt_plugin* plugin)
{
	if (bxt->version < 1)
		return 0;

	api = bxt;
	api->on(plugin, BXT_EVENT_HUD, draw, NULL);
	return 1;
}
```

- Check `version` before using newer functions. `hook_bxt` and `game_function` need version 3, `offer` and `request` need version 5, and `measure`, `plugin_times` and `printing_plugin` need version 6. `hud_hidden`, `keys_off` and `always_get_keys` need version 9. Also write it as `api` in `plugin.json`.
- Return 0 if the plugin can't work, after telling the player why with `print`.
- The `argv` of a command only has its arguments, and not the name of the command. `argc` is 0 without arguments.
- Only use the API from the game's main thread.
- Commands, variables, events and hooks are removed when the plugin is unloaded. Undo everything else in `BXT_EVENT_UNLOAD`.

## Changing the game

Bunnymod XT has already found many of the game's functions in each version. `hook_bxt` puts your function in front of one of them:

```cpp
static int (__cdecl* next_V_FadeAlpha)();

static int __cdecl V_FadeAlpha()
{
	// Call the next function to do what the game does, or don't call it to replace it.
	return next_V_FadeAlpha() / 2;
}

// In bxt_plugin_main:
api->hook_bxt(plugin, "engine:V_FadeAlpha", (void*)V_FadeAlpha, (void**)&next_V_FadeAlpha);
```

The name starts with `engine:`, `client:`, `server:` or `sdl:`. The functions and their parameters are in `HOOK_DECL` in Bunnymod XT's [modules](https://github.com/AmRazzie/BunnymodXT-Plugin/tree/plugin-system/BunnymodXT/modules): `HwDLL.hpp` is the engine, `ClientDLL.hpp` the client and `ServerDLL.hpp` the server. Your function needs the same parameters and calling convention.

| To do this | Use |
| --- | --- |
| Change a function that Bunnymod XT hooks | `hook_bxt` |
| Call the game's own version of that function | `game_function` |
| Change another function that a library of the game exports | `symbol` and `hook` (only Windows) |
| Change any other function | `find_pattern` and `hook` (only Windows) |
| Use the game's interfaces and variables | `get_interface` with `sdk/hlsdk.hpp` |

`sdk/hlsdk.hpp` has the parts of the Half-Life SDK that go with them. The [camera](../plugins/camera) is an example of a plugin that uses most of this.

## Working with other plugins

Several plugins can change the same function, both with `hook_bxt` and, since version 5, with `hook`. The plugin that was loaded last is called first, and the function it calls next is the one of the plugin before it. If a plugin doesn't call the next function, the plugins before it don't run either. In older versions `hook` returns 0 for the second plugin.

A plugin can also offer functions to others. Put them in a struct, in a header that other plugins can copy:

```cpp
typedef struct offer_example
{
	int (BXT_CALL *count)();
} offer_example;
```

The plugin that has them:

```cpp
static const offer_example functions = { Count };

// In bxt_plugin_main:
api->offer(plugin, "offer-example", 1, &functions);
```

The plugin that uses them:

```cpp
const offer_example* other = (const offer_example*)api->request(plugin, "offer-example", 1);
if (other)
	show(other->count());
```

- The number is the version of the struct. Only add functions to its end, and increase the version when you do. `request` returns `NULL` if the other plugin has an older version than you ask for.
- Start the name with your plugin's name, because each name can only be used once.
- Your plugin should also work without the other one. Players can unload it at any time, so call `request` every time instead of keeping the pointer.
- If the other plugin keeps a pointer to something in yours, or yours keeps one to something in the other, clear it in `BXT_EVENT_PLUGIN_UNLOAD`. The other plugin's functions still work during that event, and not after it.
- `BXT_EVENT_PLUGIN_LOAD` tells when another plugin has been loaded.

[offer-example](../examples/offer-example) and [request-example](../examples/request-example) are two small plugins that do all of this.

## Hidden HUDs and turned off keybinds

From version 9, players can hide everything that a plugin draws with `bxt_plugins_hud`, and turn off the keybinds of all plugins with `bxt_plugins_keys`. Most plugins don't have to do anything for this.

- The events for drawing don't come while your plugin is hidden, so do everything else in `BXT_EVENT_FRAME`. If you also draw in a detour, check `hud_hidden` there.
- While the keybinds are off, detours of `engine:Key_Event` and `client:HUD_Key_Event` only hear about released keys, and keys don't run your commands. If your plugin needs those detours for something else, call `always_get_keys` once and check `keys_off` in them.
- Close an open menu in both cases, so that it doesn't keep the mouse.

## Working in every version of the game

- `game_function` returns `NULL` if the function isn't found in this version. Your function is never called then, so tell the player what doesn't work.
- Before calling a pointer from `get_interface`, check that it isn't `NULL`. Some are only there while a map is running.
- Avoid `find_pattern`, because the code is different in each version. Some versions also have encrypted libraries, where patterns aren't in the file but only in the memory of the running game.
- The game can load its client and server libraries again. Hooks made with `hook_bxt` stay, but the ones made with `hook` have to be made again, for example from `client:HUD_Init`.
- The build uses the static runtime, so players don't have to install anything.

## Adding it to this repository

1. The folder in `plugins` needs the code, `CMakeLists.txt`, `plugin.json` and a `README.md` with its commands and variables.
2. Add it to the table in the [main README](../README.md). The build finds the folder by itself.
3. If parts of it work without the game, add tests to `tests`.
4. Test it with `sv_cheats 0`, and in the versions of the game that it should support.

`sdk/HLSDK` and `sdk/bxt_plugin.h` are copies from Bunnymod XT, so don't change them here.
