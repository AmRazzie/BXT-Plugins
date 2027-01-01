# BXT-Plugins

Plugins for [BunnymodXT-Plugin](https://github.com/AmRazzie/BunnymodXT-Plugin/tree/plugin-system). There are two kinds:

- **Luau plugins** are scripts. They are easy to make, work in every version of the game, and can't use your files or start programs.
- **DLL plugins** are compiled programs. They can change anything in the game.

## Plugins

| Plugin | Kind | What it does |
| --- | --- | --- |
| [camera](plugins/camera) | DLL | A camera you place in the level, with its view in a corner of the screen or in a video, and a menu to play demos and move in them. There are pages about its [cameras](plugins/camera/CAMERAS.md), [demos](plugins/camera/DEMOS.md), [menu](plugins/camera/MENU.md), [videos](plugins/camera/ENCODER.md) and [how it works](plugins/camera/TECHNICAL.md). |
| [console-qol](plugins/console-qol) | DLL | Hides, combines, highlights, searches and saves the lines in the console, finds commands, and stops the overflow messages in demos. |
| [Debugger](plugins/Debugger) | DLL | Explains errors and crashes of plugins and Bunnymod XT, and what to do about them. Can log errors and how long each plugin takes. |
| [hlinspect](plugins/hlinspect) | Luau | Shows monster schedules, routes, sounds, scripted sequences and nodes. |
| [presets](plugins/presets) | DLL | A menu for saving your settings, loaded plugins and key binds as presets. |
| [raw-input](plugins/raw-input) | DLL | Raw mouse input that keeps the cursor working in menus. Replaces RInput. |
| [strafe-guide](plugins/strafe-guide) | Luau | Shows whether you strafe too slow or too fast, the timing of your jumps, and the time you lose. |
| [tankfird](plugins/tankfird) | Luau | The features from Tankfird's version of Bunnymod XT. |

## Installing

1. Copy the plugin's folder to `bxt_plugins` next to `BunnymodXT-Plugin.dll`. For DLL plugins you need the compiled folder, not the one with the code.
2. Run `bxt_plugins_enable 1` in the console, and then `bxt_plugins_load <name>`, with the name of the plugin's folder. You only need to do this once for each plugin.

The compiled plugins are under Artifacts in the latest run on the [Actions](https://github.com/AmRazzie/BXT-Plugins/actions) page, each as its own download. The commands for managing plugins are in the [plugin system's guide](https://github.com/AmRazzie/BunnymodXT-Plugin/blob/plugin-system/plugins/README.md#using-plugins).

If something doesn't work, install [Debugger](plugins/Debugger) and run `bxt_debug`. It tells you why.

**Only use plugins from people you trust**, especially DLL plugins, which have full access to your computer.

## Making a plugin

| | Luau | DLL |
| --- | --- | --- |
| Guide | [Making a Luau plugin](docs/luau-plugins.md) | [Making a DLL plugin](docs/dll-plugins.md) |
| Example | [luau-example](examples/luau-example) | [dll-example](examples/dll-example) |
| You need | A text editor | Visual Studio 2022 and CMake |
| Can do | Draw on the HUD and in the world, add commands and variables, read entities and memory | Everything, including changing the game's functions |
| After a mistake | The plugin is unloaded, and the console shows the line | The game can crash |

Start new plugins on their own branch.

## Building

`cmake -B build -A Win32` and `cmake --build build --config Release` build everything into `build/bxt_plugins`. `ctest --test-dir build -C Release` runs the tests, which don't need the game.

## License

See [LICENSE](LICENSE). [hlinspect](plugins/hlinspect) is under the [GNU GPL version 3](plugins/hlinspect/LICENSE.txt).
