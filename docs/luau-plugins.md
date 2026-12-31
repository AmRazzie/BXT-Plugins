# Making a Luau plugin

A Luau plugin is a folder with `main.lua`, written in [Luau](https://luau.org). It needs no compiler, and the same plugin works in every version of the game on Windows and Linux.

If you need something that isn't on this page, such as changing how the game draws or runs, make a [DLL plugin](dll-plugins.md) instead.

## Getting started

1. Copy [`examples/luau-example`](../examples/luau-example) to `bxt_plugins` next to `BunnymodXT-Plugin.dll`, and give the folder a new name. It can have letters, digits, `-` and `_`.
2. Change the names of the commands and variables in `main.lua`, because two plugins can't use the same ones.
3. Run `bxt_plugins_enable 1` in the console, and then `bxt_plugins_load <name>`. Run the second one again after each change. You don't need to restart the game.

A small plugin looks like this:

```lua
local enabled = bxt.cvar("bxt_my_plugin_enabled", "1")

bxt.on("hud", function(hud)
	if enabled:bool() then
		local velocity = bxt.player().velocity
		hud:text(10, 200, string.format("%.1f", math.sqrt(velocity.x ^ 2 + velocity.y ^ 2)))
	end
end)
```

Commands and variables have the same name in the console as in the script, so features from other versions of Bunnymod XT can keep their names. A plugin can't use the names of the game's or Bunnymod XT's own commands and variables: it isn't loaded, and the console shows the name.

If a script has an error, it's unloaded, and the console shows the file and the line. The same happens if one call takes longer than 250 ms, or if the script uses more than 64 MB of memory. Scripts can't start programs, and the only files they can write are text files in their own folder.

The [Debugger](../plugins/Debugger) plugin explains these errors in plain words, and `bxt_debug_what "message"` explains one that somebody sent you.

The optional `plugin.json` has text for `bxt_plugins_list`. `api` is the lowest plugin API version the plugin needs, currently `6`:

```json
{ "version": "1.0", "author": "You", "description": "What it does.", "api": 1 }
```

## Functions

### Basics

Positions, velocities and angles are Luau [vectors](https://luau.org/library#vector-library): `vector.create(x, y, z)`, `v.x`, `a + b`, `vector.magnitude(v)`.

| Function | |
| --- | --- |
| `bxt.print(...)`, `print(...)` | Prints to the console. |
| `bxt.run(text)` | Runs a console command after the current ones. |
| `bxt.command(name, function(...))` | Adds a command. The function gets its arguments as strings. `"+name"` and `"-name"` also work. |
| `bxt.cvar(name, default)` | Adds a variable, which is remembered after restarting the game, with `:bool()`, `:number()`, `:int()`, `:string()` and `:set(value)`. |
| `bxt.getcvar(name)` | The value of any variable in the game as a string, or `nil`. |
| `bxt.append_text(name, text)` | Adds text to the end of `name.txt` in the plugin's folder. Needs API 2. |
| `bxt.date()` | The date and time of the computer, such as `2026-01-31 18:30:00`. Needs API 2. |
| `require("file")` | Runs `file.lua` from the plugin's folder once and returns what it returned. |
| `bxt.time()`, `bxt.map()`, `bxt.build()` | Game time, map name, and engine build such as `6153`. |
| `bxt.timer()` | The BXT timer in seconds, and whether it's running. |
| `bxt.player()` | A table with `origin`, `velocity`, `viewangles`, `health`, `armor`, `waterlevel` and `accurate`. |
| `bxt.view()` | Position and angles of the camera. |
| `bxt.angle_vectors(angles)` | The forward, right and up vectors. |
| `bxt.plugin`, `bxt.system`, `bxt.api` | Name of the plugin's folder, `"windows"` or `"linux"`, and the plugin API version. |

### Events

`bxt.on(event, function)` calls the function when something happens:

| Event | |
| --- | --- |
| `"hud"` | Drawing the HUD. Gets `hud`. |
| `"world"` | Drawing the world. Gets `world`. |
| `"frame"` | Every frame, also in the menu. |
| `"map"` | The server has loaded a map. Gets its name. The entities don't exist yet. |
| `"timer"` | The BXT timer has changed. Gets `"start"`, `"stop"` or `"reset"`. |
| `"stuck"` | The player is stuck. `bxt.set_ground_entity(number)` works only here. |
| `"unload"` | The plugin is about to be unloaded. |
| `"plugin_load"`, `"plugin_unload"` | Another plugin has been loaded, or is about to be unloaded. Gets its name. Needs API 5. |
| `"demo_record"` | Recording a demo has started, or goes on in another level. Needs API 7, like the ones below. |
| `"demo_play"` | A demo has started to play, or goes on in another level. |
| `"demo_stop"` | Recording or playing has ended. |
| `"demo_data"` | The playing demo has data from this plugin. Gets it as a [buffer](https://luau.org/library#buffer-library). |

### Drawing

Colors are from 0 to 255. In the `"hud"` event:

| Function | |
| --- | --- |
| `hud:text(x, y, text [, r, g, b])` | Draws text and returns where it ends. The default color is `con_color`. |
| `hud:list(x, y, lines)` | Draws a list of lines, continuing in the next column at the bottom of the screen. |
| `hud:text_width(text)` | |
| `hud:place(x, y, offset, anchor)` | The position with strings like the ones in `bxt_hud_*_offset` and `bxt_hud_*_anchor`. |
| `hud.width`, `hud.height`, `hud.line_height` | |
| `bxt.to_screen(point)` | Where a point in the world is on the screen, or `nil` if it's behind the camera. |

In the `"world"` event:

| Function | |
| --- | --- |
| `world:color(r, g, b [, a])`, `world:line_width(width)` | |
| `world:mode(name)` | `"add"` (default), `"color"`, `"alpha"` or `"normal"`. |
| `world:line(from, to)` | |
| `world:lines(points)` | Many lines at once from an array of vectors, two for each line. Much faster than separate lines. |
| `world:triangles(points)` | |
| `world:box(corner, corner)`, `world:wirebox(corner, corner)` | |
| `world:pyramid(base, width, height)`, `world:sphere(center, radius)` | |

### Entities

These need a running server, so they return `nil` or an empty list in demos and on other servers.

| Function | |
| --- | --- |
| `bxt.entities([filter])` | An array of entities. The filter is a class name, or a table with any of `classname` (`"monster_*"` matches a prefix), `min`, `max`, `movetype`, `solid`, `not_solid` and `rotating`. It's faster than checking them in the script. |
| `bxt.entity(number)`, `bxt.player_entity()` | |
| `bxt.trace(from, to [, options])` | Options: `hull` (`"point"`, `"stand"`, `"duck"`, `"large"`), `entity` (use its size instead of a hull), `ignore` (the player by default), `ignore_monsters`. Returns `fraction`, `endpos`, `normal`, `entity`, `all_solid`, `start_solid`, `in_open`, `in_water`, `plane_distance` and `hitgroup`. |
| `bxt.in_pvs(entity)` | Whether the entity's eyes are in the area potentially visible from the camera. Use it only in `"hud"`, `"labels"` and `"world"`: in `"frame"` it can crash the game while a level loads. |
| `bxt.move()` | The player movement state: `on_ground`, `count`, and `physents` with `index`, `name`, `info`, `active` and `entity`. |

Entities have the fields of `entvars_t`, such as `entity.classname`, `entity.origin`, `entity.health` or `entity.groundentity`, and also `index`, `valid`, `private_data` and `entvars`. Fields that aren't set are `nil`, and so are all fields after the entity is removed. Entities can't be changed from scripts.

### Demos

A plugin can save its own data in the demos that the player records, and gets it back at the same moment when the demo is played. Demos with data also play without the plugin. Needs API 7.

| Function | |
| --- | --- |
| `bxt.demo.write(data)` | Saves a string or a buffer of up to 1 MB. Returns `false` if no demo is being recorded, or if `"demo_record"` hasn't come yet. |
| `bxt.demo.recording()`, `bxt.demo.playing()` | |

```lua
bxt.on("demo_record", function()
	bxt.demo.write("1 hello") -- 1 is the version of the data.
end)

bxt.on("demo_data", function(data)
	print(buffer.tostring(data))
end)
```

- At `"demo_record"`, save everything that is needed from there on, and later only what changes, to keep demos small.
- At `"demo_play"`, forget everything from before. A demo can start again at any time, for example when the camera plugin goes back in it.
- Start the data with a number for its version, so that newer versions of the plugin can still read old demos.
- The data belongs to the name of the plugin's folder. If the folder gets another name, the plugin doesn't get the data of older demos.
- Plugins that are loaded in the middle of a demo get `"demo_record"` or `"demo_play"` too.

### Memory

For debugging tools. Addresses differ between game versions, so check `bxt.build()`. Reading a wrong address returns `nil` and doesn't crash the game.

| Function | |
| --- | --- |
| `bxt.memory.read(address, size)` | A Luau [buffer](https://luau.org/library#buffer-library). |
| `bxt.memory.string(address [, max])` | |
| `bxt.memory.module(name)` | Address and size of `"engine"`, `"client"`, `"server"` or a file name. |
| `bxt.memory.find(module, "8B 44 ?? 04")` | |
| `bxt.memory.symbol(module, name)` | |
| `bxt.memory.world_graph()` | Address of the node graph. |
| `bxt.entity_from_address(address)` | |

## Adding it to this repository

1. Put the folder in `plugins` with `main.lua`, `plugin.json` and a `README.md` with its commands and variables.
2. Add it to the table in the [main README](../README.md). The build finds it by itself.
3. Test it with `sv_cheats 0`, and in the versions of the game that it should support.
