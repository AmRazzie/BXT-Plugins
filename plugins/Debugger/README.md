# Debugger

Tells you in plain words why a plugin or Bunnymod XT has an error or crashed, and what to do about it.

Copy this folder to `bxt_plugins` next to `BunnymodXT-Plugin.dll` and run `bxt_plugins_enable 1` and `bxt_plugins_load Debugger`. It works with `sv_cheats 0`, and it's made for versions 3248, 4554 and 6153 of the game.

Keep the name of the folder, with its upper case `D`. Plugins are loaded in the order of their names, and upper case comes first. That way it also sees what goes wrong while the other plugins are loaded.

## Errors as they happen

There's nothing to turn on. When something goes wrong, the explanation appears in the console below the error:

```
Plugin my-plugin was turned off because of an error: main.lua:3: attempt to index nil with 'origin'
[Debugger] The plugin "my-plugin" had an error, so it was turned off.
  Where: main.lua, line 3: local position = bxt.player_entity().origin
  Why: The script wants "origin" from a value that is nil, which means that there's nothing there.
  What to do: Check the value before using it, for example with "if value then". [...]
```

It explains:

- **Plugins that don't load**: a missing DLL and its name, a 64-bit DLL, a folder inside a folder, a mistake in `plugin.json`, or a Bunnymod XT that is too old.
- **Mistakes in Luau plugins**, with the line of the script.
- **Conflicts**, when two plugins use the same command or variable.
- **Commands with an old name**, such as `bxt_plugin_load`, which is now `bxt_plugins_load`.
- **Unknown commands** that start with `bxt_` or belong to one of your plugins, and which plugin that is.
- **Features of Bunnymod XT that don't work** in your version of the game or your mod.
- **Demos** that run `-mlook` or `+strafe`, which change how the mouse works and look like a broken plugin.

The same explanation is only shown once until the game is restarted.

## Crashes

When the game crashes, the plugin writes a report. The next time you start the game, the console says what happened and which DLL plugin most likely did it. The reports are in the `crashes` folder in the plugin's folder.

If a plugin crashes the game while it's starting, a window tells you how to turn that plugin off.

## Commands

| Name | What it does |
| --- | --- |
| `bxt_debug` | Checks all plugins and Bunnymod XT, and explains every problem it finds. |
| `bxt_debug_what "message"` | Explains a message that you copied from the console or got from someone else. |
| `bxt_debug_crash` | Shows the last crash again. |
| `bxt_debug_report` | Writes everything to `report.txt` in the plugin's folder, to send to the author of a plugin. |
| `bxt_debug_explain` | `1` (default) explains errors as they happen. `0` only does it when you use the commands. |

The report has the last 300 lines of your console. Lines with `password` or `rcon` are left out, and so is the name of your Windows user in paths. Read it before you give it to others.

## Good to know

- It also works with an older `BunnymodXT-Plugin.dll`, where the commands are still called `bxt_plugin_load` and so on. The explanations use the names that yours has.
- An error that Debugger doesn't know is still in `bxt_debug` and in the report, but without a reason.
- "Most likely" in a crash report is a guess. The game can crash later, and in another place, than where the mistake was made.
- Crashes are only found while the plugin is loaded, and only on Windows. A few kinds, such as a program closing itself after an internal error, leave no report.
- Luau plugins can't crash the game by themselves, so crash reports only name DLL plugins.
- If another plugin hides lines in the console, those lines aren't explained as they happen. `bxt_debug` still finds the problem.

## For authors

The second part of a crash report has the error, and the calls that led to it as an offset in each DLL. With the `.pdb` or `.map` file of your build you can find the function that belongs to `your-plugin + 0x1234`.
