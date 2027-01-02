# Presets

A menu in the game for saving your settings as presets and switching between them, for example one for practice, one for runs and one for recording.

Copy this folder to `bxt_plugins` next to the Bunnymod XT library, run `bxt_plugins_enable 1`, and give the menu a key:

```
bind F7 bxt_presets
```

It works with `sv_cheats 0`, and needs a Bunnymod XT library with plugin API 12. The Plugins menu also has an *Open menu* button for it.

## The menu

It looks like the Plugins menu, and gets its colors, font, size, transparency and pointer speed from there. While it's open, there's a bar at the top of the screen for switching to the menus of other plugins, and the menu stays below it. Only one menu is open at a time, so opening another one closes this one.

The saved presets are on the left. On the right is what the selected preset has, and what loading it would change, as *current -> saved*. Use the mouse, or the keys that are written on the buttons. The arrow keys and the mouse wheel choose a preset, and the wheel over the list of differences scrolls it. Drag the title to move the menu, and the corner at the bottom right to change its size.

The game goes on behind the menu, and it gets the keys that the menu doesn't use, so you can walk. If one of your walking keys is also a key of a button, such as S, it walks, and isn't written on the button. While you type a name, all keys are for the name.

The menu is only there while you are in a map. It doesn't open while the keybinds of plugins are off with `bxt_plugins_keys`, or while it's hidden with `bxt_plugins_hud`.

A preset can include any of these, and you choose which ones when you save or update it:

- **BXT settings:** the variables of Bunnymod XT.
- **Plugin settings:** the variables of the plugins.
- **Which plugins are loaded.**
- **Key binds.**

Loading a preset only changes what's in it. *Undo last load* brings back what you had before, and undoing again returns to the preset. Undo is forgotten when you close the game or reload this plugin.

### When the game starts

The plugin remembers which preset you loaded last, and loads it again when the game starts. The menu shows it as *loaded*. If you loaded a preset with everything and then one with only key binds, it remembers both.

It loads what's saved in the preset. To keep changes that you make later, update the preset, or turn this off with *Load at start* in the menu. It comes after `config.cfg` and `autoexec.cfg`, so the preset wins if they have the same settings.

If the game crashes while a preset is loading, that preset isn't loaded at the next start.

## Commands

| Command | What it does |
| --- | --- |
| `bxt_presets` | Opens and closes the menu. |
| `bxt_presets_load <name>` | Loads a preset. Without a name, it lists them. |
| `bxt_presets_save <name>` | Saves everything as a preset. One that already exists is replaced, and keeps the same parts. |
| `bxt_presets_undo` | The same as *Undo last load*. |

Presets can have their own keys: `bind F8 "bxt_presets_load practice"`.

## Editing and sharing

Each preset is a text file in the `saved` folder of this plugin. You can edit it while the game runs, and it's read again each time you load it. To share a preset, send the file.

```
// BXT settings
bxt_hud_speedometer "1"

// Plugin settings
bxt_camera_size "0.3"

// Plugins that are loaded
bxt_plugins_load camera
bxt_plugins_unload tankfird

// Key binds
bind "F" "impulse 100"
unbind "MOUSE3"
```

- Lines that you delete are left alone when you load the preset, so it can also have just a few binds.
- You can add other variables of the game, such as `fps_max "100"`. Other commands don't work here. If a line is wrong, the menu says which one.
- Updating a preset in the menu replaces the whole file, also what you wrote in it.
- Presets from before version 0.4 have `bxt_plugin_load` and `bxt_plugin_unload` in them, the old names of these commands. They still work here.
- Binds can run any command, so look at the binds of presets that you get from others.

Keep the `saved` folder and `last.txt` when you update the plugin.

## Settings

| Variable | Default | What it does |
| --- | --- | --- |
| `bxt_presets_restore` | `1` | Whether the last preset is loaded when the game starts. |
| `bxt_presets_plugin_settings` | `bxt_* hli_*` | Which variables are saved as plugin settings. Add the names from other plugins, or ones of the game like `sensitivity`. `*` means anything. |
| `bxt_presets_exclude` | `_bxt_* bxt_tas_* bxt_taslog*` | Which variables are never saved. |

## Good to know

- Keys that open the menu or load a preset keep doing that, even if a preset has something else on them.
- Settings of a plugin that hasn't been loaded since the game started aren't in the game, so they are skipped.
- If you load a plugin's preset without *Which plugins are loaded*, the plugin itself stays as it is.
- The menu finds your binds in the game's memory. If that doesn't work in your version of the game, it says so when you save, and you can still write them in the file.
- The speed of the pointer is the one for all menus, under Options in the Plugins menu.
