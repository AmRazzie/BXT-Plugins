# Bunnyhop route

Draws the fastest bunnyhops it can find through the level: where to jump, which way to strafe, and how fast you should be. You choose the way with checkpoints, or let it find the way to the exit by itself.

## Getting started

1. Copy the `bhop-route` folder to `bxt_plugins`, next to `BunnymodXT-Plugin.dll`.
2. Run `bxt_plugins_enable 1` in the console. If plugins are already on, run `bxt_plugin_load bhop-route` instead.
3. Start a map. After a few seconds the route to the exit appears.
4. If it goes the wrong way, go to a place that the route should go through and run `bxt_route_checkpoint_add`. Add the checkpoints in the order of the run.
5. Load a save from the beginning, or run `bxt_route_restart`, and follow the route.

For the best results use a `BunnymodXT-Plugin.dll` with plugin API 4. Older ones work too, but then the calculation takes longer, and the route goes over electric rails and other things that hurt less than `bxt_route_max_damage`.

It works with `sv_cheats 0`. It only shows the route and doesn't move the player. It needs your own server, so it shows nothing in demos or on other people's servers.

When you update the plugin, keep `settings.json` in its folder. It has your checkpoints and settings.

## What you see

| Color | Meaning |
| --- | --- |
| Blue line | Strafe left in the air. |
| Orange line | Strafe right in the air. |
| White line | No jump: run, crouch, swim, climb, or ride an elevator. |
| Green square | Jump here. The number is the speed that the route has there, and `duck` means that you have to duck in the air. |
| Gray line | The rest of the route. |
| Yellow box with a number | A checkpoint that you haven't reached yet. |

The text on the left side shows how long the rest of the route takes and how many jumps it has. If you go more than 96 units away from the route, or jump at a speed that is over 20% different, a new route is calculated from where you are. When you load a save, the way through the level is remembered, so it's faster.

### With the strafe guide

If [strafe-guide](../strafe-guide) 0.4 is loaded too, arrows next to its bar show which way to strafe now:

```
<<<  [    o    |         ]        strafe left
     [         |    o    ]  >     strafe right, and it's almost time to change to left
```

Each arrow is 0.1 seconds, up to 5. They are green when you strafe that way, yellow when you don't, and white when you aren't strafing. `bxt_hud_strafe_guide_route 0` hides them. This needs plugin API 4.

## Commands

| Command | What it does |
| --- | --- |
| `bxt_route_checkpoint_add` | Adds a checkpoint where you are, after the other ones. |
| `bxt_route_checkpoint_remove [number]` | Removes a checkpoint, or the last one without a number. |
| `bxt_route_checkpoint_clear` | Removes all checkpoints of this map. |
| `bxt_route_restart` | Starts from the first checkpoint again. |
| `bxt_route_next_exit` | Changes the exit, if the map has many. By default it's the nearest one, except for the one next to where the map started, which is usually the way back. |

## Variables

| Variable | Default | What it does |
| --- | --- | --- |
| `bxt_route` | `1` | `0` turns the route off. |
| `bxt_route_find_exit` | `1` | `0` ends the route at the last checkpoint, instead of the exit. |
| `bxt_route_strafe_quality` | `60` | How much speed you gain in the air, in percent of what is possible. `100` is a perfect strafe like in a TAS. `60` is a good jump of a record run. [strafe-guide](../strafe-guide) shows yours. |
| `bxt_route_ground_frames` | `0.7` | How many frames too long you stay on the ground at each jump, on average. `0` is right for autojump. |
| `bxt_route_strafes` | `3` | How many strafes you do in a jump. It only changes the colors of the line and the arrows of the strafe guide. |
| `bxt_route_jumps` | `5` | How many jumps are shown in color. |
| `bxt_route_speeds` | `1` | `0` hides the speeds at the jumps. |
| `bxt_route_max_damage` | `30` | How much health a fall can take, or a dangerous place such as electric rails. The route never goes through places that hurt more. It goes through the ones that hurt less only when the other ways are much longer. |
| `bxt_route_time` | `5` | How many milliseconds of each frame the calculation can take. Lower it if the game stutters during the calculation, or raise it to get the route sooner. |
| `bxt_route_traces` | `400` | The same as a number of traces, for a `BunnymodXT-Plugin.dll` that is older than plugin API 4. |
| `bxt_hud_route` | `1` | `0` hides the text. |
| `bxt_hud_route_offset`, `bxt_hud_route_anchor` | `""`, `"0 0.5"` | Where the text is, like the ones of the Bunnymod XT HUD. |

The checkpoints of each map are in their own variable, such as `bxt_route_checkpoints_c1a0`. Copy its value to share them:

```
bxt_route_checkpoints_c1a0 "800 0 36, 800 1200 36"
```

## Where checkpoints are needed

The plugin sees the shape of the level, but not how its machines work. Add a checkpoint:

- at each button that you have to press
- before and after a train or a teleporter
- where you use a gauss or explosion boost, before and after it
- where the text says `No way to the exit, add a checkpoint`

If it can't find a way to the next checkpoint, the route ends as near to it as it can get. After you have passed that place, a new route starts from where you are.

It goes through doors and things that break, because they are usually open or broken when you get there. It also uses ladders, deep water to fall into, and simple elevators, but it doesn't know how long you have to wait for them.

## How exact is it?

- **It's the fastest route that it found**, not a proven optimum. It tries thousands of jumps, but there can be a faster one.
- **It was compared with a record run** on the maps of Half-Life, outside the game. Without checkpoints, it found a way to the exit for a bit more than half of them. Where the run has no boosts and no waiting, the time of the route was often within about 10% of the run.
- **Not included:** gauss and explosion boosts, the long jump, ducktaps, surfing on slopes, pushing things, monsters in the way, and places with another gravity, such as in Xen.
- **The speed limit for jumps** follows `bxt_bhopcap`. When it's on, the route stays just below the limit, because jumping faster than that loses speed.
- **The movement variables** of the game and your frame rate are used, so the route differs between 100 and 250 FPS.

## How it works

1. `way.lua` finds the places that the player can walk, jump, drop, crouch or climb to, and how far each of them is from the goal.
2. `bhops.lua` simulates jumps and strafes from the player, continues from the most promising ones, and keeps the fastest.
3. `main.lua` runs these a little in each frame, follows the player, and draws the route.
