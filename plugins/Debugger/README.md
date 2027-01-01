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

When the game crashes, the plugin writes a report. The next time you start the game, the console says what happened and which DLL plugin most likely did it, if there is one. It also says which game it was, such as `Half-Life\gearbox, version 6153`. The reports are in the `crashes` folder in the plugin's folder.

It also knows a crash that no plugin causes: picking up a weapon that you don't have yet while it's still falling. The game can delete that weapon from your hands afterwards, and crashes when it uses it.

If a plugin crashes the game while it's starting, a window tells you how to turn that plugin off.

## Logs

Set `bxt_debug_log 1` to write everything that goes wrong to files, and how long your plugins take. It's off by default, and your choice is remembered. The files are in the `logs` folder in the plugin's folder:

- `camera.txt`, `presets.txt` and so on: one file for each plugin.
- `general.txt`: the frames of the game, and errors that aren't from one plugin.

The files have:

- **Errors**, with the time, the map or the demo, and the explanation if there is one. If the same error happens many times, it's written once, and then how many times it came again.
- **A summary every 10 seconds**: how long an average frame and the slowest one took, and how much of that each plugin used. It also has `fps_max`. If maps were loaded, it says how many times and how long that took.
- **Slow frames**, right away, except for loading a map. That's a frame that took three times as long as usual, and over 20 ms longer than `fps_max` allows. So it's fine to change `fps_max` while you play. A plugin that took over 5 ms and three times as long as usual is listed too.

`bxt_debug_times 1` shows the times on the screen instead. The two work together or alone.

The times of the plugins need plugin API 6. With an older `BunnymodXT-Plugin.dll` you only get the errors and the times of whole frames.

The time of a plugin is what it uses in its events and commands. DLL plugins can also change functions of the game, and the time they use there is part of "everything else".

When a file is full, it gets the name `camera-old.txt`, and a new one is started. The old file from before that is deleted, so each plugin uses at most twice the size you set.

## Commands

| Name | What it does |
| --- | --- |
| `bxt_debug` | Checks all plugins and Bunnymod XT, and explains every problem it finds. |
| `bxt_debug_what "message"` | Explains a message that you copied from the console or got from someone else. |
| `bxt_debug_crash` | Shows the last crash again. |
| `bxt_debug_report` | Writes everything to `report.txt` in the plugin's folder, to send to the author of a plugin. |
| `bxt_debug_log` | `1` writes the logs. `0` is the default. |
| `bxt_debug_log_size` | How large a log file can get, in MB. The default is `2`. |
| `bxt_debug_times` | `1` shows on the screen how long the frames and the plugins take. `0` is the default. |
| `bxt_debug_explain` | `1` (default) explains errors as they happen. `0` only does it when you use the commands. |

The report has the last 300 lines of your console. Lines with `password` or `rcon` are left out of it and of the logs, and so is the name of your Windows user in paths. Read it before you give it to others.

## Good to know

- It also works with an older `BunnymodXT-Plugin.dll`, where the commands are still called `bxt_plugin_load` and so on. The explanations use the names that yours has.
- An error that Debugger doesn't know is still in `bxt_debug` and in the report, but without a reason.
- "Most likely" in a crash report is a guess. A plugin is only named as the cause if it was close to the crash. If it was further away, the report just mentions it. The game can crash later, and in another place, than where the mistake was made.
- Crashes are only found while the plugin is loaded, and only on Windows. A few kinds, such as a program closing itself after an internal error, leave no report.
- Luau plugins can't crash the game by themselves, so crash reports only name DLL plugins.
- If another plugin hides lines in the console, those lines aren't explained as they happen. `bxt_debug` still finds the problem.

## For authors

The second part of a crash report has the error, and the calls that led to it as an offset in each DLL. With the `.pdb` or `.map` file of your build you can find the function that belongs to `your-plugin + 0x1234`.
