# HLInspect as a plugin

Shows what the monsters are doing and why, in the level and in a menu. It's a port of [HLInspect](https://github.com/hobokenn/hlinspect). Copy this folder to `bxt_plugins` next to the Bunnymod XT library and run `bxt_plugins_enable 1`, and then `bxt_plugins_load hlinspect`. You only need to do this once. It works with `sv_cheats 0`, and only shows things, without changing the game.

Since version 3.0 it's a DLL. If you had an older version, delete its files that end with `.lua` first, because a folder can't have both. Your settings and demos stay.

It works on Windows with Half-Life, Opposing Force, Deleted Scenes, Gunman Chronicles and mods that didn't change the monster code much. `hli_status` shows what was found in your version of the game. On your own server, and in [demos](#demos) that were recorded with the plugin. It needs a Bunnymod XT library with plugin API 7. With API 8 and camera 2.58 or newer, the texts next to monsters and sounds are also in every view of the camera plugin.

The text of a monster starts at its feet, or higher up if the view doesn't show them. Monsters move about 10 times a second, and since version 1.6 the text moves smoothly in between, like the game draws the models. Demos also have what's needed for this since version 1.6.1. In older ones the text can shake a little. The position in the text, the boxes and the lines are where the monster really is for the game.

| Variable | What it shows |
| --- | --- |
| `hli_nodes 1` | The node graph. `hli_node_links 0` hides the links between the nodes. |
| `hli_cine 1` | Scripted sequences as red pyramids, upside down if monsters can interrupt them, and red lines to the monsters they control. `hli_cine_possess 0` hides the lines. |
| `hli_routes 1` | Where the monsters are walking to, as green lines. |
| `hli_sounds 1` | Sounds that monsters can hear. |
| `hli_sound_links 1` | Blue lines from the monsters to the sound they hear. |
| `hli_bbox 1` | Boxes of the monsters. |
| `hli_bigmomma 1` | Nodes for Gonarch. |
| `hli_npc_track_all 1` | The name, state, schedule, task, position and more next to every monster, also the ones that appear later. See [Tracking all monsters](#tracking-all-monsters). |
| `hli_npc_dead 1` | Which dead monsters are shown. `0` shows none, `1` (at first) the ones that died while playing, and `2` also the ones that the map places dead, such as `monster_scientist_dead`. Monsters that you track on their own are always shown. |
| `hli_npc_spawnflags 1` | The spawn flags in the text of the monsters, with their numbers and names. |
| `hli_squads 1` | Yellow lines from the monsters to the leader of their squad, a yellow pyramid above each leader, and the squad in the text. |
| `hli_sound_range 1` | Circles around the sounds, as far as monsters hear them. Tentacles hear twice as far. |
| `hli_hide 1` | Hides everything from this plugin. `hli_hide 0` brings back what you had on. Tracking and saving data in demos go on while it's hidden. |
| `hli_demo 0` | Doesn't save the data in demos. It's on at first. |

| Command | What it does |
| --- | --- |
| `hli_menu` | Opens and closes [the menu](#the-menu). |
| `hli_pick` | Lets you [click a monster in the level](#clicking-monsters-in-the-level), and opens the menu with it. |
| `hli_npc_track_add` | Shows the name, state, schedule, task, position and more next to the monster you aim at. |
| `hli_npc_track_name <name>` | Gives the monster you aim at your own name, and tracks it. Without a name, removes it. |
| `hli_npc_rename <number or name> <new name>` | Gives a monster your own name without aiming at it. Without a new name, removes it. |
| `hli_npc_track_del` | Forgets all monsters that you tracked or named. |
| `hli_npc_track_list` | Lists the monsters that are shown, with their numbers, and the ones that are remembered but not shown or not on this map. |
| `hli_npc_track_exclude <type or name>` | Leaves monsters out of `hli_npc_track_all`. |
| `hli_npc_track_exclude_del <type or name>` | Removes one of these filters. |
| `hli_npc_track_exclude_list`, `hli_npc_track_exclude_clear` | Lists or removes all filters, also the ones that are there at first. |
| `hli_npc_track_exclude_defaults` | Adds the filters that are there at first again, and keeps your own. |
| `hli_cine_radius_nearest_add` | Shows the radius of the nearest scripted sequence. Needs `hli_cine 1`. |
| `hli_cine_radius_nearest_del` | Hides the nearest of the shown ones. |
| `hli_cine_radius_all`, `hli_cine_radius_clear` | Shows or hides all of them. |
| `hli_status` | Shows what the plugin found in the game's library. |

Tracked monsters are remembered when you change the level or load a save, until you quit the game or unload the plugin. The game makes all monsters anew then, so the plugin finds them by their type, names from the map, model and the places where it has seen them. Monsters with the same name are numbered. Identical monsters that stand or walk very close together can get each other's numbers.

## The menu

`hli_menu` opens a menu that works like the one of the camera plugin. It needs a key, because it doesn't work while the console is open. Choose one in its options, or with `bind`:

```
bind F9 "hli_menu"
```

The same key or Esc closes it. The game goes on behind it, and you can play while it's open.

**Hold Alt to use the mouse and the keys of the menu.** Without it, they are for the game, and the keys that you walk with always are. A right click on a free place keeps the pointer until you press Alt again or Esc. In demos, the keys of the buttons work without Alt.

- **Monsters** lists all monsters on the map. The ones in gray are left out by a filter. Click one to see what it's doing, its squad and its spawn flags. It has an orange box in the level while the menu is open. **Right click** one for a list of what you can do with it.
- **Show** turns on and off everything that the variables above do.
- **Filters** has the filters of `hli_npc_track_all`.
- **Options** has the look of the menu and its keybinds. Click a keybind and press the new key. Holding Esc removes it. Without a key for the pointer, the menu always has the mouse and all keys while it's open.

Click a tab or press Tab to change it. **Left click** a setting for its next value, and **right click** it for the one before. The arrow keys and Enter work too. The mouse wheel only scrolls lists. The text at the bottom explains what the pointer is on.

**Search**, or I, finds monsters, settings and keys in all tabs. Enter or a click goes there, and Esc ends the search.

Drag the top of the menu to move it, and an edge or a corner to change its size.

### Clicking monsters in the level

While the menu is open and you hold Alt, every monster that you can see has a frame, and the orange one is what a click selects. The mouse wheel goes to the next one, for monsters that are behind each other. This also works in demos, and in the views of the camera plugin.

**Pick in the level**, P or the command `hli_pick` close the menu until you click a monster, so that nothing is in front of them. A right click or Esc cancels.

| Variable | What it does |
| --- | --- |
| `hli_menu_speed 1` | How fast the mouse moves the pointer. |
| `hli_menu_transparency 10` | How much you see through the menu, in percent. |
| `hli_menu_position`, `hli_menu_size`, `hli_menu_keys` | Where it is, how big it is, and its keybinds. Set by the menu. Empty is how they are at first. |

The menu doesn't have the pointer on Linux while a demo plays.

Nihilanth has no schedules or tasks. Its text has its level, irritation and number of spheres instead, which decide what it does.

## Tracking all monsters

`hli_npc_track_all 1` shows the text for all monsters, with their numbers in front. Filters leave some of them out, and also out of the lines of `hli_routes` and `hli_sound_links`, by their type, their name from the map or your own name. `*` is any text, and upper and lower case are the same:

```
hli_npc_track_exclude monster_human_*
hli_npc_track_exclude monster_zombie
```

- Cockroaches, barnacles, satchels and turrets (`monster_turret`, `monster_miniturret` and `monster_sentry`) are left out at first. To see one of these types, remove its filter, such as `hli_npc_track_exclude_del monster_barnacle`. If you already had your own filters before version 1.5, add these with `hli_npc_track_exclude_defaults`.
- Monsters that you track with `hli_npc_track_add` or `hli_npc_track_name` are shown with their routes and sound lines even if a filter matches them.
- The filters are remembered after restarting the game, in the variable `hli_npc_track_excluded`.

`hli_npc_rename 12 Bob` names the monster with the number 12. Instead of the number, you can use the text that is shown for it, your own name, its name from the map or its type, if only one monster has it. Put it in quotes if it has spaces: `hli_npc_rename "Big Bob" Tim`. The numbers can change when a level or save is loaded, but the names stay with the monsters. Naming a monster this way doesn't track it, so it's shown only with `hli_npc_track_all 1`.

## Demos

While the plugin is loaded, the demos you record also have its data: the monsters with their state, schedule, task, route and sound, and the scripted sequences, sounds and nodes. Everything is saved, also what you don't have turned on. `hli_demo 0` turns this off.

When you play the demo, turn on the same variables as in the game. The monsters that you tracked while recording have their text and names again. To choose others:

- `hli_npc_track_add` and `hli_npc_track_name` are for the monster in the middle of the screen, also behind a wall. If there are several, it's the one that looks the largest.
- `hli_npc_track_del` also hides the ones that were tracked while recording.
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
