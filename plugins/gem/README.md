# GEM

A tool for Ground Entity Manipulation: making the game think that you stand on an entity you aren't touching, so that it moves you through walls when it moves. It also has the other features from [Tankfird's version](https://github.com/Tankfird/BunnymodXT/tree/testing) of Bunnymod XT. This plugin was called `tankfird` before version 1.1.

Copy this folder to `bxt_plugins` next to the Bunnymod XT library and run `bxt_plugins_enable 1`, and then `bxt_plugins_load gem`. You only need to do this once. It works with `sv_cheats 0`.

If you have the old `tankfird` plugin, run `bxt_plugins_unload tankfird` first and remove its folder. Both use the same commands, so they can't be loaded together.

## Finding an entity for the setup save

To be pushed by an entity, you need a setup save where you stand on something with the right number in the right slot of the physents list. The plugin finds them:

1. Get stuck where you want to go through the wall, save, and load that save.
2. Run `bxt_gem_mark`. It marks the entities that are moving, and lists the ones that could move later. To choose them yourself, give their numbers, such as `bxt_gem_mark 59`.
3. Go to an earlier map, or load a save there, and set `bxt_hud_gem_finder 2`. It lists the entities with a number that works, and draws boxes around them. Green ones work from where you are now. For yellow ones, go closer or move around, because the slot depends on what is near you.
4. Stand on one. When the list says "save here", save, and load the save to see that it still says so.
5. Load the stuck save. `bxt_hud_gem_check 1` shows if the setup works.

Loading a save removes gaps from the entity numbers, so the finder uses the numbers that the entities will probably have after that. This is an estimate, which is why step 4 loads the save. The vertical line shows a place to stand on, but not whether you can get there.

| Command or variable | What it does |
| --- | --- |
| `bxt_hud_gem_check 1` | Shows if the setup works now: whether you're stuck, the slot and if it's stale, the ground entity, whether it's moving, and how far it pushes you in a frame of `bxt_ch_rot_ft` seconds. |
| `bxt_gem_mark [numbers]` | Marks the entities that should push you, and the slots in use. Run it where you get stuck. |
| `bxt_hud_gem_finder 1` | Lists the entities that you could stand on in the setup save. `2` also draws them. |
| `bxt_gem_find` | Prints the same list in the console, also with the ones that don't work and why. |
| `bxt_gem_targets`, `bxt_gem_min_slot`, `bxt_gem_target_slots` | What `bxt_gem_mark` found: entity numbers, the lowest slot that works with them, and slots that work with any entity. You can also set these yourself. |

## Push trace and lists

The commands and variables from Tankfird's version have the same names here, with one exception. Bunnymod XT already has `bxt_hud_entities`, which shows all entities, so the list with a range is `bxt_hud_entities_range`.

| Command or variable | What it does |
| --- | --- |
| `bxt_hud_entities_range 1` | Lists the entities from `bxt_hud_entities_min` to `bxt_hud_entities_max`. |
| `bxt_hud_entities_avel 1` | Lists the rotating entities. `2` also shows their think times. |
| `bxt_hud_physents 1` | Lists the entities that the player movement checks. `2` also draws their boxes, `3` fills them, and `4` only draws the boxes. |
| `bxt_ch_set_groundentity <number>` | Sets the ground entity when the player is stuck. |
| `bxt_ch_rot_pos`, `bxt_ch_rot_ang`, `bxt_ch_rot_avel` `<x> <y> <z>` | Position, angles and rotation speed of the rotating entity for the push trace. |
| `bxt_ch_rot_ft <seconds>` | Length of the frame for the push trace. |
| `bxt_ch_rot_ent [number]` | Copies the values once from the entity with the number, or from the one in front of the camera. |
| `bxt_ch_rot_follow [number]` | Like `bxt_ch_rot_ent`, but keeps following the entity as it rotates. `0` stops. |
| `bxt_ch_rot_limit 0` | Uses the whole frame for the push. By default the push stops at the entity's next think. |
| `bxt_show_rotate_trace 1` | Draws where the entity would push the player. `2` also draws the saved trace. |
| `bxt_ch_rot_trace` | Saves the current trace. |
| `bxt_hud_rotate_trace 1` | Shows the numbers of the trace. |

`bxt_hud_gem_check`, `bxt_hud_gem_finder`, `bxt_hud_entities_avel` and `bxt_hud_rotate_trace` can be moved with their `_offset` and `_anchor` variables. The range and physents lists use the ones of `bxt_hud_entities`.

## What isn't certain

The source of the engine isn't public. How a push works, and the limit at the next think, are based on Quake, which the engine comes from. The push trace is only for entities that rotate, not for doors, trains and lifts that move in a straight line.
