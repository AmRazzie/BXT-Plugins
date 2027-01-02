# HLInspect as a plugin

Shows what the monsters are doing and why, in the level and in a menu. It's a port of [HLInspect](https://github.com/hobokenn/hlinspect). Copy this folder to `bxt_plugins` next to the Bunnymod XT library and run `bxt_plugins_enable 1`, and then `bxt_plugins_load hlinspect`. You only need to do this once. It works with `sv_cheats 0`, and only shows things, without changing the game.

Since version 3.0 it's a DLL. If you had an older version, delete its files that end with `.lua` first, because a folder can't have both. Your settings and demos stay.

It works on Windows with Half-Life, Opposing Force, Deleted Scenes, Gunman Chronicles and mods that didn't change the monster code much. `hli_status` shows what was found in your version of the game. On your own server, and in [demos](#demos) that were recorded with the plugin. Since version 3.4 it needs a Bunnymod XT library with plugin API 12. With camera 2.58 or newer, the texts next to monsters and sounds are also in every view of the camera plugin.

The text of a monster starts at its feet, or higher up if the view doesn't show them. Monsters move about 10 times a second, and since version 1.6 the text moves smoothly in between, like the game draws the models. Demos also have what's needed for this since version 1.6.1. In older ones the text can shake a little. The position in the text, the boxes and the lines are where the monster really is for the game.

Nothing about the monsters is shown until you [track](#tracking-monsters) some of them, which is easiest in [the menu](#the-menu).

| Variable | What it shows |
| --- | --- |
| `hli_nodes 1` | The node graph. `hli_node_links 0` hides the links between the nodes. |
| `hli_cine 1` | Scripted sequences as red pyramids, upside down if monsters can interrupt them, and red lines to the tracked monsters they control. `hli_cine_possess 0` hides the lines. |
| `hli_routes 1` | Where the tracked monsters are walking to, as green lines. |
| `hli_sounds 1` | Sounds that monsters can hear. |
| `hli_sound_links 1` | Blue lines from the tracked monsters to the sound they hear. |
| `hli_bbox 1` | Boxes of the tracked monsters. |
| `hli_bigmomma 1` | Nodes for Gonarch. |
| `hli_npc_text 1` | The name, state, schedule, task, position and more next to each tracked monster. It's on at first. |
| `hli_npc_track_all 1` | Tracks all monsters, also the ones that appear later. See [Tracking monsters](#tracking-monsters). |
| `hli_npc_track_types` | The types and names that are tracked, with `\|` between them. Set by the menu. |
| `hli_npc_dead 1` | Which dead monsters are shown. `0` shows none, `1` (at first) the ones that died while playing, and `2` also the ones that the map places dead, such as `monster_scientist_dead`. Monsters that you track on their own are always shown. |
| `hli_npc_spawnflags 1` | The spawn flags in the text of the monsters, with their numbers and names. |
| `hli_squads 1` | Yellow lines from the tracked monsters to the leader of their squad, a yellow pyramid above each leader, and the squad in the text. |
| `hli_sound_range 1` | Circles around the sounds, as far as monsters hear them. Tentacles hear twice as far. |
| `hli_hide 1` | Hides everything from this plugin. `hli_hide 0` brings back what you had on. Tracking and saving data in demos go on while it's hidden. |
| `hli_demo 0` | Doesn't save the data in demos. It's on at first. |
| `hli_preset_auto 0` | Doesn't load the [preset](#presets) of a map by itself. It's on at first. |

| Command | What it does |
| --- | --- |
| `hli_menu` | Opens and closes [the menu](#the-menu). |
| `hli_pick` | Lets you [click monsters in the level](#clicking-monsters-in-the-level) to track them, until you press Esc or use it again. |
| `hli_npc_track_add` | Tracks the monster you aim at. |
| `hli_npc_track_name <name>` | Gives the monster you aim at your own name, and tracks it. Without a name, removes it. |
| `hli_npc_rename <number or name> <new name>` | Gives a monster your own name without aiming at it. Without a new name, removes it. |
| `hli_npc_track_del` | Forgets all monsters and types that you tracked, hid or named. |
| `hli_npc_track_list` | Lists the tracked monsters, with their numbers, and the ones that are remembered but not tracked or not on this map. |
| `hli_npc_track_exclude <type or name>` | Leaves monsters out of `hli_npc_track_all`. |
| `hli_npc_track_exclude_del <type or name>` | Removes one of these filters. |
| `hli_npc_track_exclude_list`, `hli_npc_track_exclude_clear` | Lists or removes all filters, also the ones that are there at first. |
| `hli_npc_track_exclude_defaults` | Adds the filters that are there at first again, and keeps your own. |
| `hli_cine_radius_nearest_add` | Shows the radius of the nearest scripted sequence. Needs `hli_cine 1`. |
| `hli_cine_radius_nearest_del` | Hides the nearest of the shown ones. |
| `hli_cine_radius_all`, `hli_cine_radius_clear` | Shows or hides all of them. |
| `hli_preset_save <name>` | Saves what you track and show as a [preset](#presets), or replaces the one with this name. |
| `hli_preset_load <name>`, `hli_preset_delete <name>` | Loads or deletes a preset. |
| `hli_preset_map <preset> [maps]` | The preset loads by itself on these maps, such as `c1a4/c1a4i`. Without a map, it only loads when you choose it. |
| `hli_preset_list` | Lists the presets and their maps. |
| `hli_status` | Shows what the plugin found in the game's library. |

Tracked monsters are remembered when you change the level or load a save, until you quit the game or unload the plugin. The game makes all monsters anew then, so the plugin finds them by their type, names from the map, model and the places where it has seen them. Monsters with the same name are numbered. Identical monsters that stand or walk very close together can get each other's numbers.

## The menu

`hli_menu` opens the menu. It has the same look as the Plugins menu, with the size, text, colors, transparency and pointer speed that you choose there. While it's open, there's a bar at the top of the screen for switching to the menus of other plugins, and the menu stays below it. Only one full menu is open at a time, so opening another one closes it, also while the pointer is hidden. You can also open it from the Plugins menu. It needs a key, because it doesn't work while the console is open. Choose one in its options, or with `bind`:

```
bind F9 "hli_menu"
```

The same key or Esc closes it. The game goes on behind it, and you can play while it's open.

**The menu has the mouse pointer when it opens.** Press Alt to look around and shoot, and press it again to have the pointer back. The keys that you walk with are always for the game.

**Keep the pointer on**, or K, is on at first. With it off, you hold Alt to use the menu, and the keys of the buttons only work while you hold it, except in demos. Then a right click on a free place keeps the pointer until you press Alt again or Esc. While you don't have the pointer, another menu can open next to this one.

- **Monsters** has the tracked monsters at the top, and below them the others on the map by their type. Click **track** or **remove** at the end of a row to change that, for one monster or for its whole type. Click the name of a monster to see what it's doing, its squad and its spawn flags. It has an orange box in the level while the menu is open. **Right click** one for a list of what you can do with it, such as tracking only this one.
- **Show** turns on and off everything that the variables above do. What you turn on for monsters is only for the tracked ones.
- **Presets** saves all of this for a map, or to use it again later. See [Presets](#presets).
- **Options** has the look of the menu and its keybinds. Click a keybind and press the new key. Holding Esc removes it. Without a key for the pointer, the menu always has the mouse and all keys while it's open.

Click a tab or press Tab to change it. **Left click** a setting for its next value, and **right click** it for the one before. The arrow keys and Enter work too. The mouse wheel only scrolls lists. The text at the bottom explains what the pointer is on.

**Search**, or I, finds monsters, settings and keys in all tabs. Enter or a click goes there, and Esc ends the search.

Drag the top of the menu to move it, and its corner at the bottom right, its right edge or its bottom edge to change its size.

### Clicking monsters in the level

While the menu is open and you have the pointer, every monster that you can see has a frame. The tracked ones are green, and the orange one is what a click takes. **Left click** a monster to track it and see what it's doing, and **right click** it to stop tracking it. The mouse wheel goes to the next one, for monsters that are behind each other. This also works in demos, and in the views of the camera plugin.

**Pick in the level**, P or the command `hli_pick` close the menu while you click as many monsters as you want, so that nothing is in front of them. Esc, or a right click where no tracked monster is, ends this.

| Variable | What it does |
| --- | --- |
| `hli_menu_keep_pointer 1` | The menu has the pointer without holding a key. It's on at first. |
| `hli_menu_position`, `hli_menu_size`, `hli_menu_keys` | Where it is, how big it is, and its keybinds. Set by the menu. Empty is how they are at first. |

The menu needs the pointer of the plugin system, which doesn't work on Linux yet.

Nihilanth has no schedules or tasks. Its text has its level, irritation and number of spheres instead, which decide what it does.

## Tracking monsters

Texts, routes, boxes and lines are only for the tracked monsters. Before version 3.1, routes, boxes and lines were for all of them. To have that again, use `hli_npc_track_all 1`, and `hli_npc_text 0` if you don't want the texts.

- You can track single monsters, and whole types, also with the ones that appear later. Types are remembered after restarting the game, and single monsters until you quit it. A [preset](#presets) also keeps single monsters.
- If you remove a monster from a tracked type, it stays hidden. What you choose for one monster wins over its type, until you track or remove the type again.
- **Track a type or a name** at the end of the list is for types that aren't on the map now. `*` is any text, so `monster_human_*` is for all of the soldiers. Names from the map and your own names work too.
- **Stop tracking all** also turns off **Track all**. The names stay.

`hli_npc_track_all 1`, or **Track all** in the menu, tracks everything. Then you can **hide** monsters and types in the list instead. The types that you hide are the same as the filters of `hli_npc_track_exclude`:

```
hli_npc_track_exclude monster_human_*
hli_npc_track_exclude monster_zombie
```

- Cockroaches, barnacles, satchels and turrets (`monster_turret`, `monster_miniturret` and `monster_sentry`) are hidden at first. To see one of these types, click **show type** or use `hli_npc_track_exclude_del monster_barnacle`.
- Monsters that you track with `hli_npc_track_add` or `hli_npc_track_name` are there even if a filter matches them.
- The filters are remembered after restarting the game, in the variable `hli_npc_track_excluded`.

`hli_npc_rename 12 Bob` names the monster with the number 12. Instead of the number, you can use the text that is shown for it, your own name, its name from the map or its type, if only one monster has it. Put it in quotes if it has spaces: `hli_npc_rename "Big Bob" Tim`. The numbers can change when a level or save is loaded, but the names stay with the monsters. Naming a monster this way doesn't track it, so you still have to do that to see it.

## Presets

A preset has the monsters and types that you track or hide, the names that you gave, and everything in the tab **Show**. It doesn't have the look and the keybinds of the menu, `hli_hide` and `hli_demo`.

**Save as a new preset** in the tab **Presets** asks for a name. The first preset that you save on a map is for that map, and loads by itself when you enter it. Turn off **Load the preset of a map by itself** if you don't want this.

- Click **load** at the end of a row to load a preset now. It replaces what you track and show on this map.
- Click the name of a preset to see what it has, to rename it, or to change the map. **Right click** it to replace it with what you have now, or to delete it.
- Changes aren't saved in the preset by themselves. Use **Replace it with what you have now** for that.
- **Loads by itself on** can be for several maps, with `/` between them: `c1a4/c1a4i`. `*` is any text, so `c1a*` is for all maps that start like that, and only `*` is for all maps without their own preset. The name of the map itself wins over these, and a longer text over a shorter one. Each map can only be in one preset.
- On a map without a preset, everything stays as it was on the map before.
- Loading a save or restarting on the same map doesn't load the preset again, so your changes stay. Neither does going to another map that has the same preset.
- Tracked monsters that change the level with you stay tracked, also if the preset doesn't have them.

### Single monsters in saves

A save doesn't tell which monster is which, so the plugin finds them by their type, model, names from the map, their number, and where they were at which time. If a save has as many monsters of that kind as when you tracked it, their order tells which one it is, wherever it has gone. While a preset is loaded, it also learns more about its monsters, for the saves that you make while you track them.

If some monsters of the same kind are already gone in a save, this isn't always certain. A monster that isn't found is in the list of the tab **Monsters** under **Tracked, but not found here**. Right click the right monster in the list and choose **This is**, and the preset remembers it for this save. Do the same if the plugin took the wrong one. The only one of its kind is always taken.

Monsters that the map makes later, such as soldiers from a helicopter, often can't be found when you start the map again, so track their type or name instead.

Loading a preset while a demo plays changes the settings and types, but not the single monsters. Presets don't load by themselves in demos.

They are in `presets.txt` in the folder of the plugin. Keep this file when you update the plugin. You can also give it to others.

## Demos

While the plugin is loaded, the demos you record also have its data: the monsters with their state, schedule, task, route and sound, and the scripted sequences, sounds and nodes. Everything is saved, also what you don't have turned on. `hli_demo 0` turns this off.

When you play the demo, turn on the same variables as in the game. The monsters that you tracked while recording are tracked again, with their names. The ones that you hid while `hli_npc_track_all` was on aren't hidden. To choose others:

- `hli_npc_track_add` and `hli_npc_track_name` are for the monster in the middle of the screen, also behind a wall. If there are several, it's the one that looks the largest.
- `hli_npc_track_del` also stops tracking the ones from the recording.
- `hli_cine_radius_nearest_add` and `hli_cine_radius_nearest_del` use the place where the player is in the demo.

`hli_npc_track_all`, its filters and `hli_npc_rename` also work in demos. Names that you gave while recording are there too, with `hli_npc_rename` since version 1.4. Removing a name that was given while recording brings back the recorded one.

This doesn't change the demo, and it's forgotten when you quit the game. `hli_status` tells if the demo has data. The demo also plays without the plugin, and demos from before version 1.2 don't have the data.

Demos from before version 2.0 don't have the spawn flags, squads, sound ranges and details of Nihilanth.

`In PVS` is about your view when you recorded the demo, not about the camera that you watch it with.

## About

Differences from the original:

- Routes, sounds, sound lines, boxes and Gonarch's nodes are always on in the original. Here they have variables and are off at first.
- The boxes and the lines to scripted sequences are for all monsters, instead of only some.
- `hli_wallhack` and `hli_fade_remove` aren't here, because Bunnymod XT has `bxt_wallhack` and `bxt_fade_remove`.
- The web dashboard and controlling the game from other programs aren't here.

HLInspect is licensed under the GNU GPL version 3, and so is this folder. See [LICENSE.txt](LICENSE.txt). The rest of Bunnymod XT has its own license.
