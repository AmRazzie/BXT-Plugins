# HLInspect as a plugin

Shows what the monsters are doing and why. It's a port of [HLInspect](https://github.com/hobokenn/hlinspect). Copy this folder to `bxt_plugins` next to the Bunnymod XT library and run `bxt_plugins_enable 1`, and then `bxt_plugins_load hlinspect`. You only need to do this once. It works with `sv_cheats 0`, and only shows things, without changing the game.

It works on Windows with Half-Life, Opposing Force, Deleted Scenes, Gunman Chronicles and mods that didn't change the monster code much. `hli_status` shows what was found in your version of the game. On your own server, and in [demos](#demos) that were recorded with the plugin. It needs a Bunnymod XT library with plugin API 7. With API 8 and camera 2.58 or newer, the texts next to monsters and sounds are also in every view of the camera plugin.

| Variable | What it shows |
| --- | --- |
| `hli_nodes 1` | The node graph. `hli_node_links 0` hides the links between the nodes. |
| `hli_cine 1` | Scripted sequences as red pyramids, upside down if monsters can interrupt them, and red lines to the monsters they control. `hli_cine_possess 0` hides the lines. |
| `hli_routes 1` | Where the monsters are walking to, as green lines. |
| `hli_sounds 1` | Sounds that monsters can hear. |
| `hli_sound_links 1` | Blue lines from the monsters to the sound they hear. |
| `hli_bbox 1` | Boxes of the monsters. |
| `hli_bigmomma 1` | Nodes for Gonarch. |
| `hli_demo 0` | Doesn't save the data in demos. It's on at first. |

| Command | What it does |
| --- | --- |
| `hli_npc_track_add` | Shows the name, state, schedule, task, position and more next to the monster you aim at. |
| `hli_npc_track_name <name>` | Gives the monster you aim at your own name, and tracks it. Without a name, removes it. |
| `hli_npc_track_del` | Stops showing it for all monsters, and forgets them. |
| `hli_npc_track_list` | Lists these monsters, also the ones that aren't on this map. |
| `hli_cine_radius_nearest_add` | Shows the radius of the nearest scripted sequence. Needs `hli_cine 1`. |
| `hli_cine_radius_nearest_del` | Hides the nearest of the shown ones. |
| `hli_cine_radius_all`, `hli_cine_radius_clear` | Shows or hides all of them. |
| `hli_status` | Shows what the plugin found in the game's library. |

Tracked monsters are remembered when you change the level or load a save, until you quit the game or unload the plugin. The game makes all monsters anew then, so the plugin finds them by their type, names from the map, model and the places where it has seen them. Monsters with the same name are numbered. Identical monsters that stand or walk very close together can get each other's numbers.

## Demos

While the plugin is loaded, the demos you record also have its data: the monsters with their state, schedule, task, route and sound, and the scripted sequences, sounds and nodes. Everything is saved, also what you don't have turned on. `hli_demo 0` turns this off.

When you play the demo, turn on the same variables as in the game. The monsters that you tracked while recording have their text and names again. To choose others:

- `hli_npc_track_add` and `hli_npc_track_name` are for the monster in the middle of the screen, also behind a wall. If there are several, it's the one that looks the largest.
- `hli_npc_track_del` also hides the ones that were tracked while recording.
- `hli_cine_radius_nearest_add` and `hli_cine_radius_nearest_del` use the place where the player is in the demo.

This doesn't change the demo, and it's forgotten when you quit the game. `hli_status` tells if the demo has data. The demo also plays without the plugin, and demos from before version 1.2 don't have the data.

`In PVS` is about your view when you recorded the demo, not about the camera that you watch it with.

## About

Differences from the original:

- Routes, sounds, sound lines, boxes and Gonarch's nodes are always on in the original. Here they have variables and are off at first.
- The boxes and the lines to scripted sequences are for all monsters, instead of only some.
- `hli_wallhack` and `hli_fade_remove` aren't here, because Bunnymod XT has `bxt_wallhack` and `bxt_fade_remove`.
- The web dashboard and controlling the game from other programs aren't here.

HLInspect is licensed under the GNU GPL version 3, and so is this folder. See [LICENSE.txt](LICENSE.txt). The rest of Bunnymod XT has its own license.
