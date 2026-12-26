# Bunnyhop route and strafe guide

- **The route** draws the fastest bunnyhops it can find through the level: where to jump, which way to strafe, and how fast you should be. You choose the way with checkpoints, or let it find the way to the exit by itself.
- **The strafe guide** shows how good your strafes, jumps and scrolling are while you play, and how much time you lose on each map. It has [its own part](#strafe-guide) below.

Each of them works without the other. `bxt_route 0` turns off the route, and `bxt_hud_strafe_guide 0`, `bxt_hud_jump_guide 0` and `bxt_hud_scroll_guide 0` hide the strafe guide.

## Getting started

1. Copy the `bhop-route` folder to `bxt_plugins`, next to `BunnymodXT-Plugin.dll`.
2. Run `bxt_plugins_enable 1` in the console. If plugins are already on, run `bxt_plugin_load bhop-route` instead.
3. Start a map. After a few seconds the route to the exit appears.
4. If it goes the wrong way, go to a place that the route should go through and run `bxt_route_checkpoint_add`. Add the checkpoints in the order of the run.
5. Load a save from the beginning, or run `bxt_route_restart`, and follow the route.

### If you had the separate strafe-guide plugin

It's a part of this plugin now, with the same commands and variables. Two plugins can't use the same names, so remove the old one:

1. Close the game.
2. To keep your old stats, move `stats.txt` from the `strafe-guide` folder to the `bhop-route` folder.
3. To keep your old settings, move `settings.json` too. If the `bhop-route` folder already has one, open both in a text editor instead and copy the lines of the old one into it. Every line except the last one needs a comma at the end.
4. Delete the `strafe-guide` folder from `bxt_plugins`.
5. Start the game.

### Good to know

For the best results use a `BunnymodXT-Plugin.dll` with plugin API 4. Older ones work too, but then the calculation takes longer, and the route goes over electric rails and other things that hurt less than `bxt_route_max_damage`.

It works with `sv_cheats 0`. It only shows the route and doesn't move the player. It needs your own server, so it shows nothing in demos or on other people's servers.

When you update the plugin, keep `settings.json` and `stats.txt` in its folder. They have your checkpoints, settings and saved stats.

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

## Commands of the route

| Command | What it does |
| --- | --- |
| `bxt_route_checkpoint_add` | Adds a checkpoint where you are, after the other ones. |
| `bxt_route_checkpoint_remove [number]` | Removes a checkpoint, or the last one without a number. |
| `bxt_route_checkpoint_clear` | Removes all checkpoints of this map. |
| `bxt_route_restart` | Starts from the first checkpoint again. |
| `bxt_route_next_exit` | Changes the exit, if the map has many. By default it's the nearest one, except for the one next to where the map started, which is usually the way back. |

## Variables of the route

| Variable | Default | What it does |
| --- | --- | --- |
| `bxt_route` | `1` | `0` turns the route off. |
| `bxt_route_find_exit` | `1` | `0` ends the route at the last checkpoint, instead of the exit. |
| `bxt_route_strafe_quality` | `60` | How much speed you gain in the air, in percent of what is possible. `100` is a perfect strafe like in a TAS. `60` is a good jump of a record run. The [strafe guide](#strafe-guide) shows yours. |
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

## How exact is the route?

- **It's the fastest route that it found**, not a proven optimum. It tries thousands of jumps, but there can be a faster one.
- **It was compared with a record run** on the maps of Half-Life, outside the game. Without checkpoints, it found a way to the exit for a bit more than half of them. Where the run has no boosts and no waiting, the time of the route was often within about 10% of the run.
- **Not included:** gauss and explosion boosts, the long jump, ducktaps, surfing on slopes, pushing things, monsters in the way, and places with another gravity, such as in Xen.
- **The speed limit for jumps** follows `bxt_bhopcap`. When it's on, the route stays just below the limit, because jumping faster than that loses speed.
- **The movement variables** of the game and your frame rate are used, so the route differs between 100 and 250 FPS.

## Strafe guide

Start a map and bunnyhop. The text appears under the crosshair. It shows nothing in demos or on other people's servers.

### What the text means

#### Strafes, while you strafe in the air

| Text | Meaning |
| --- | --- |
| `Too slow 45%` | Turn the mouse faster. |
| `Too fast 45%` | Turn the mouse slower. |
| `Good 85%` | You gain most of the possible speed. |

The percentage is how much of the possible speed you gain. The bar below it shows how far you are from the best angle:

```
[    o    |         ]   too slow
[         o         ]   perfect
[         |    o    ]   too fast
```

The ends of the bar are 10 degrees from the best angle.

Arrows next to the bar show which way to strafe to follow the route:

```
<<<  [    o    |         ]        strafe left
     [         |    o    ]  >     strafe right, and it's almost time to change to left
```

Each arrow is 0.1 seconds until it's time to strafe the other way, up to 5. They are green when you strafe that way, yellow when you don't, and white when you aren't strafing.

#### Jumps, for 2 seconds after each jump

FOG means frames on ground. 1 is the best, because the ground doesn't slow you down.

| Text | Meaning |
| --- | --- |
| `1 FOG`, `Perfect` | You jumped on the first possible frame. |
| `3 FOG`, `Too early by 2 frames` | You pressed `+jump` before you landed. |
| `3 FOG`, `Too late by 2 frames` | You pressed `+jump` after the first possible frame. |
| `No jump`, `Too early by 1 frame` | You pressed `+jump` before you landed and didn't jump at all. |
| `2 FOG`, `Ducktap` | You ducktapped. 2 is the best for ducktaps. |

If you pressed `+jump` both before and after landing, the closer press is shown. Jumps after more than half a second on the ground aren't shown.

#### Scrolling, for 2 seconds after each scroll

| Text | Meaning |
| --- | --- |
| `Scroll too slow` | Fewer than 25 presses per second. You get more FOG on average. |
| `Scroll too fast` | More than a quarter of the presses were ignored by the game. |
| `Scroll good` | Neither of these. |

Below it are the presses per second and how many were ignored, such as `76 per second, 20 of 30 ignored`.

**Why presses are ignored:** the game checks `+jump` once per frame, and only jumps if it wasn't pressed in the frame before. So at most every second frame can have a press that works, which is 50 per second at 100 FPS.

#### The last map, for 10 seconds after a level change

The stats of the map you just left are on the left side of the screen:

```
Last map: c1a0
Time lost: 0.94 s
  FOG: 0.94 s
  Strafes: 0.00 s
Jumps: 6, 0% with 1 FOG
Average FOG: 4.0
Too early: 0, too late: 6
Strafes: 100%
```

`Strafes` at the end is the average percentage of your strafes. If you visit a map more than once, all visits are counted together. Nothing is shown if you didn't jump or strafe on the map.

### Commands

| Command | What it does |
| --- | --- |
| `bxt_strafe_guide_stats` | Prints the stats of each map. |
| `bxt_strafe_guide_stats_save` | Adds the stats to `stats.txt` in the plugin's folder. Needs a Bunnymod XT with plugin API 2. |
| `bxt_strafe_guide_stats_reset` | Clears the stats. `bxt_timer_reset` does this too. |

#### Stats for a run

1. Run `bxt_strafe_guide_stats_auto 1` once, or `2` to also save the stats to the file.
2. Run `bxt_timer_reset` before the run, and use the BXT timer as usual.
3. The stats are printed when the timer stops.

They look like this:

```
c1a0: 0.94 s lost (FOG 0.94 s, strafes 0.00 s)
  6 jumps, 0% with 1 FOG, average 4.0 FOG, 0 too early, 6 too late, strafes 100%
```

### Variables

| Variable | Default | What it does |
| --- | --- | --- |
| `bxt_hud_strafe_guide` | `1` | `0` hides the strafes. |
| `bxt_hud_strafe_guide_route` | `1` | `0` hides the arrows of the route. |
| `bxt_hud_jump_guide` | `1` | `0` hides the jumps. |
| `bxt_hud_scroll_guide` | `1` | `0` hides the scrolling. |
| `bxt_hud_strafe_guide_good` | `70` | A strafe is good from this percentage. |
| `bxt_hud_scroll_guide_slow` | `25` | Fewer presses per second than this are too slow. |
| `bxt_hud_strafe_guide_map_stats` | `10` | How many seconds the last map is shown after a level change. `0` hides it. |
| `bxt_strafe_guide_stats_auto` | `0` | When the BXT timer stops: `1` prints the stats, `2` also saves them. |

#### Moving the text

Each text has two variables, which work like the ones of the Bunnymod XT HUD:

| Text | Offset in pixels | Starting point on the screen |
| --- | --- | --- |
| Strafes | `bxt_hud_strafe_guide_offset` | `bxt_hud_strafe_guide_anchor` |
| Jumps | `bxt_hud_jump_guide_offset` | `bxt_hud_jump_guide_anchor` |
| Scrolling | `bxt_hud_scroll_guide_offset` | `bxt_hud_scroll_guide_anchor` |
| Last map | `bxt_hud_strafe_guide_map_stats_offset` | `bxt_hud_strafe_guide_map_stats_anchor` |

The starting point is `"0.5 0.5"` by default, which is the middle of the screen, and `"0 0.25"` for the last map. `"0 0"` is the top left corner and `"1 1"` is the bottom right. For example, this moves the jumps 200 pixels to the right of the middle and 100 down:

```
bxt_hud_jump_guide_offset "200 100"
```

### How exact is the strafe guide?

- **FOG** is counted from the server's player after every frame.
- **The best strafe angle** is calculated from your speed, movement keys, frame rate, ducking, `sv_airaccelerate` and `sv_maxspeed`. The percentage is an average over about 0.15 seconds, and it ignores walls.
- **The time lost** is an estimate. It compares you with a player on the same path who always has 1 FOG, and with one who always strafes at the best angle. Walls slow them down too. They start again from your speed when you stop bunnyhopping: after half a second on the ground, in water or on a ladder.
- **Strafes** are only counted while you hold the movement keys.
- **Saves:** if you load a save and play a part again, both tries are in the stats.
- **Ignored presses** can be more than shown, because several presses in the same frame look like one. If every frame has a press, it looks the same as holding the key, and nothing is shown.

## How it works

1. `way.lua` finds the places that the player can walk, jump, drop, crouch or climb to, and how far each of them is from the goal.
2. `bhops.lua` simulates jumps and strafes from the player, continues from the most promising ones, and keeps the fastest.
3. `route.lua` runs these a little in each frame, follows the player, and draws the route.
4. `guide.lua` and `stats.lua` are the strafe guide.
