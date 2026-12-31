# Cameras

This page is about the cameras of the [camera plugin](README.md). They work while you play and while a [demo](DEMOS.md) plays.

- [The tab for cameras](#the-tab-for-cameras)
- [The tab for paths](#the-tab-for-paths)
- [Commands](#commands)
- [Settings](#settings)
- [Multiple cameras](#multiple-cameras)
- [Several cameras at once](#several-cameras-at-once)
- [Camera presets](#camera-presets)
- [Switching by itself](#switching-by-itself)
- [Moving along a path](#moving-along-a-path)
- [Locking a camera](#locking-a-camera)
- [Following](#following)
- [Freecam](#freecam)
- [Controlling a camera](#controlling-a-camera)
- [Seeing the cameras in the level](#seeing-the-cameras-in-the-level)
- [Saves](#saves)
- [Recording videos](#recording-videos)

Every map has its own cameras. They stay when you load a save or come back to the map, until you close the game or reload the plugin. Save them to keep them for longer.

Some keys that are useful:

```
bind F8 "bxt_camera_menu"
bind c "bxt_camera_place"
bind f "bxt_camera_freecam"
bind v "bxt_camera_control"
bind n "bxt_camera_next"
bind KP_PLUS "bxt_camera_zoom_in"
bind KP_MINUS "bxt_camera_zoom_out"
```

## The tab for cameras

`bxt_camera_menu` opens [the menu](MENU.md). On the tab **Cameras**:

- **On the left** are the cameras of the map. Click one to select it, or use Page Up and Page Down. The lock next to a camera [locks it](#locking-a-camera) with a click. It's orange for a locked one. Right click one for a list of what you can do with it, or the free place below them for what is for all cameras.
- **On the right** are the settings of the selected camera, in four parts that you can close, each in its own box. The camera's picture shows a change right away.

At first, the menu only shows the settings that most people need. **All settings** below the list of cameras changes that, and **Simple settings** there changes it back. Settings that would do nothing now are never there, for example the distance of a camera that follows nothing. The [search](MENU.md#search) finds all of them.

| Part | What's there |
| --- | --- |
| **View** | The field of view. |
| **Following** | What the camera follows and how, see [Following](#following). **Follow** goes from nothing to you, then to the last entity that you [picked](#picking-an-entity) for this camera, and then to [your projectiles](#following-projectiles). If there is none yet, it follows nothing until you pick one. |
| **Starting and stopping** | When the camera starts to follow, and what it does when its target is out of view: it keeps following, stays where it is, or goes back to where it started. |
| **Automatic switching** | When the [next camera](#switching-by-itself) comes. |

The buttons for the selected camera:

| Button | What it does |
| --- | --- |
| **New camera** | Asks for the [camera preset](#camera-presets) that you want, and adds a camera with it. |
| **Place last preset** | Adds a camera with the preset that you chose last, without asking. While you fly, the new camera stays there and you fly on. |
| **Control camera** | Lets you [fly the selected camera](#controlling-a-camera) to another place. |
| **Turn with mouse** | Lets you [turn the camera](#turning-it-with-the-mouse) with your mouse while you play. Only cameras that move behind something have it. |
| **Lock camera** | [Locks](#locking-a-camera) it, so that it can't be moved by accident. |
| **Remove** | Removes it from the map. |

The others are in the lists that you get with a right click, and their keys work too:

| Where you right click | What's there |
| --- | --- |
| A camera | **Rename**, and **Use defaults** and **Make default**, which give the camera the default settings for following, or use the ones of this camera for all new cameras. The part **Automatic switching** has its own rows for this. |
| The free place below the cameras | **Save as new** and **Load** for [saves](#saves). |

**Freecam** and some more buttons are [the same on every tab](MENU.md#using-it). What is for all cameras is in [the options](MENU.md#the-options).

While you fly a camera, opening the menu stops it until you close the menu. With a key for [playing while it's open](MENU.md#playing-while-the-menu-is-open), you can go on flying.

## The tab for paths

The tab **Path** is for [moving a camera along a path](#moving-along-a-path). `bxt_camera_path_menu` opens the menu with it.

- **On the left** are the same cameras, and **on the right** is the path of the selected one, with its points at the end. Click a point to go there.
- **New point** adds one where the camera is, or where the [freecam](#freecam) is while you fly it. **Move point** puts the point that you added or clicked last there, and **Remove point** removes it.
- **Remove path** removes all points. It has no key, so that it isn't pressed by accident.
- **Path** in the options has the line in the level, and the same line in the camera's picture.

## Commands

### Placing and viewing

| Command | What it does |
| --- | --- |
| `bxt_camera_place` | Places a new camera where you are, looking where you look. While you fly the freecam or a camera, it's placed there, and you go on flying. |
| `bxt_camera_place_last` | The same, with the [camera preset](#camera-presets) that you chose last. |
| `bxt_camera_set <x> <y> <z> <pitch> <yaw>` | Puts the selected camera at an exact position. `bxt_camera_place` prints this command, so you can copy it to a config file. |
| `bxt_camera_remove` | Removes the selected camera, and selects the one before it. |
| `bxt_camera_freecam` | Lets you fly around with a [temporary camera](#freecam). Use it again to stop. |
| `bxt_camera_control` | Lets you [fly the selected camera](#controlling-a-camera) instead of moving the player. Use it again to stop. |
| `bxt_camera_orbit` | Lets you [turn the camera with your mouse](#turning-it-with-the-mouse) while it follows behind something and you keep playing. Use it again to stop. |
| `bxt_camera_speed_up`, `bxt_camera_speed_down` | Makes flying the camera faster or slower by one step. |
| `bxt_camera_switch` | Shows the camera's view on the whole screen instead of the player's view. Use it again to switch back. |
| `bxt_camera_grid` | Splits the screen between [several cameras](#several-cameras-at-once). Use it again to switch back. |
| `bxt_camera_zoom_in`, `bxt_camera_zoom_out` | Zooms in and out by one step. |
| `bxt_camera_save <name>` | Saves all cameras as a [save](#saves) with this name, for what is used now: the map, or the demo or folder if these have a save. The same name again replaces it. |
| `bxt_camera_save_for <map \| demo \| folder> <name>` | The same, and you choose what it's for. |
| `bxt_camera_load <name>` | Loads this save. Without a name, it lists your saves. |
| `bxt_camera_save_all` | Saves over the save that is used now. Without one, it makes one with the name `Cameras`. |
| `bxt_camera_load_all` | Loads the save that is used now again, without your changes. |
| `bxt_camera_saves` | Lists your saves. |
| `bxt_camera_record [name]` | [Records a video](#recording-videos). Use it again to stop. |
| `bxt_camera_status` | Prints what the camera did in the last frame. It helps to find out why something doesn't work. |

### More than one camera

| Command | What it does |
| --- | --- |
| `bxt_camera_add [name]` | Adds another camera where you are, or where the camera is while you control it, and selects it. Without a name, it gets a number. |
| `bxt_camera_add_preset <preset>` | Adds a camera with this [preset](#camera-presets). Without a name, it lists the presets. |
| `bxt_camera_save_preset <name>` | Saves the settings of the selected camera as a preset. |
| `bxt_camera_remove_preset <name>` | Removes a preset that you saved. |
| `bxt_camera_select <name>` | Selects a camera, by its name or its number in the list. |
| `bxt_camera_next`, `bxt_camera_previous` | Selects the next camera, or the one before. |
| `bxt_camera_auto_copy` | All cameras of the map [switch like the selected one](#settings-for-switching). |
| `bxt_camera_auto_moment [time]` | The selected camera [gets selected at this time of a demo](#at-moments-of-a-demo), such as `65` or `1:05`. Without a time, it's the one of the demo now. |
| `bxt_camera_auto_moment_remove <time \| all>` | Removes the moment that is the nearest to this time, or all moments of the selected camera. |
| `bxt_camera_lock [name]` | Locks the selected camera in its place, or the one with this name. Use it again to unlock it. |
| `bxt_camera_rename <name>` | Gives the selected camera another name. |
| `bxt_camera_list` | Lists the cameras of the map. |

### Following something

| Command | What it does |
| --- | --- |
| `bxt_camera_follow player` | The selected camera stays in its place, and turns to look at you. |
| `bxt_camera_follow aim` | The same with the monster or object that you are looking at. |
| `bxt_camera_follow pick` | The same with the one that you [pick with the mouse](#picking-an-entity). |
| `bxt_camera_follow projectiles` | The same with [what you shoot and throw](#following-projectiles). |
| `bxt_camera_follow <number>` | The same with the entity that has this number. |
| `bxt_camera_follow <...> behind` | The camera also moves, and stays behind you, the entity or your projectiles. |
| `bxt_camera_follow off` | The camera stays where it is now. |

### Paths

These are for [moving along a path](#moving-along-a-path). The points have numbers, starting with 1.

| Command | What it does |
| --- | --- |
| `bxt_camera_path_menu` | Opens and closes the menu on the tab for paths. |
| `bxt_camera_path` | Lists the points of the selected camera's path. |
| `bxt_camera_path_add [seconds]` | Adds a point where the camera is, with its angles and zoom. In a demo, it's for the time of the demo now. In the game, it comes this many seconds after the last point. |
| `bxt_camera_path_set <point>` | Moves a point to where the camera is. |
| `bxt_camera_path_time <point> <seconds>` | How many seconds a point comes after the one before it. In a path for a demo, it's the time in the demo, such as `65` or `1:05`. |
| `bxt_camera_path_go <point>` | The camera goes to this point. In a demo, the demo also goes to its time. |
| `bxt_camera_path_remove [point]` | Removes a point. Without a number, it's the one that you added or went to last. |
| `bxt_camera_path_clear` | Removes the whole path. |
| `bxt_camera_path_play` | The camera moves along its path from the start, or with the demo. |
| `bxt_camera_path_stop` | The camera stops where it is. |

## Settings

### The picture

| Variable | Default | What it does |
| --- | --- | --- |
| `bxt_camera` | `1` | `0` hides the picture but keeps the camera. |
| `bxt_camera_size` | `0.25` | Size of the picture, as a part of the screen from `0.05` to `1`. |
| `bxt_camera_position` | `topleft` | `topleft`, `topright`, `bottomleft` or `bottomright`. |
| `bxt_camera_fov` | `90` | Field of view of the selected camera, from `10` to `150`. |
| `bxt_camera_fov_step` | `5` | How much one step of zooming changes `bxt_camera_fov`. |
| `bxt_camera_speed` | `2` | How fast the camera flies, from `0.1` to `20`. `2` is twice as fast as normal. |
| `bxt_camera_orbit_player` | `1` | What you do while the mouse turns the camera. With `1`, you turn to where the camera looks when you move, shoot or use something. With `0`, only the camera turns. |
| `bxt_camera_crosshair` | `0` | While the camera covers the whole screen, the crosshair shows [where you aim](#the-crosshair-in-third-person). `0` leaves it in the middle. |
| `bxt_camera_player` | `1` | Whether the camera shows you. |
| `bxt_camera_far_entities` | `1` | Whether the camera shows entities, such as monsters and doors, outside the area you could see from your position. |
| `bxt_camera_far_effects` | `1` | The same for effects, such as explosions, smoke and sparks. |
| `bxt_camera_cones` | `2` | Shows [the cameras in the level](#seeing-the-cameras-in-the-level): `0` none, `1` the selected one, `2` all. |
| `bxt_camera_cones_long` | `1` | `1` draws everything that they see, until the walls. |
| `bxt_camera_ray` | `1` | `1` draws a line from the middle of each shown camera to the wall. |
| `bxt_camera_last_preset` | `Free camera` | The preset that **Place last preset** and `bxt_camera_place_last` use. It changes when you choose another one. |
| `bxt_camera_default_belongs_to` | `map` | What new cameras are for while a demo without a [save](#saves) plays: `map`, `demo` or `folder`. |

### Settings for switching

These are for [switching by itself](#switching-by-itself).

| Variable | Default | What it does |
| --- | --- | --- |
| `bxt_camera_auto` | `1` | `0` turns it off for all cameras, also the moments of demos. |

Every camera has its own values of the next ones, and they are saved with it. The variables show the values of the selected camera. The right column has the variables for new cameras:

| Variable | Default | What it does | For new cameras |
| --- | --- | --- | --- |
| `bxt_camera_auto_when` | `0` | When the next camera comes after this one: `0` never, `1` after some seconds, `2` some seconds after it first sees you, `3` when it doesn't see you, `4` at the end of its [path](#moving-along-a-path). | `bxt_camera_default_auto_when` |
| `bxt_camera_auto_seconds` | `5` | How many seconds that is with `1` and `2`. | `bxt_camera_default_auto_seconds` |
| `bxt_camera_auto_lost` | `1` | With `3`, how many seconds you have to be out of its view. A camera that moves behind you stays at least that long. | `bxt_camera_default_auto_lost` |
| `bxt_camera_auto_random` | `0` | `1` selects any other camera after this one, instead of the next one in the list. | `bxt_camera_default_auto_random` |
| `bxt_camera_auto_use` | `1` | `0` skips this camera. You can still select it yourself. | |
| `bxt_camera_select_time` | `1` | How many seconds the view takes to go to this camera when it gets selected, up to `60`. With `0` it jumps there right away. | `bxt_camera_default_select_time` |

`bxt_camera_auto_copy` gives the values of the selected camera to all cameras of the map, except for `bxt_camera_auto_use`.

### Settings for paths

Every camera has its own values of the first four, and they are saved with it.

| Variable | Default | What it does |
| --- | --- | --- |
| `bxt_camera_path_start` | `1` | The camera starts to move along its path when it gets selected and when a level loads. With `0`, only `bxt_camera_path_play` starts it. |
| `bxt_camera_path_repeat` | `0` | `1` starts the path again at its end. |
| `bxt_camera_path_speed` | `1` | How fast the camera goes through the whole path, from `0.05` to `20`. `2` is twice as fast. |
| `bxt_camera_path_seconds` | `3` | How many seconds a new point comes after the last one. |
| `bxt_camera_path_show` | `1` | Shows the path of the selected camera as a line in the level. |
| `bxt_camera_path_show_in_picture` | `1` | `1` shows the line and the cones of the other cameras in the camera's picture too, also when the camera covers the whole screen. Videos that you record never have them. |

While a demo plays, a path that was made in a demo only uses the two for the line, because it has the times of the demo.

### Settings for following

Every camera has its own values, and these variables are the ones of the selected camera.

| Variable | Default | What it does |
| --- | --- | --- |
| `bxt_camera_follow_distance` | `150` | How far `behind` stays away. |
| `bxt_camera_follow_height` | `0` | How much higher `behind` is than what it follows. |
| `bxt_camera_follow_side` | `0` | From which side `behind` sees the target, in degrees from `-180` to `180`. `90` is from its right side, `-90` from its left side, and `180` from in front of it. |
| `bxt_camera_follow_tilt` | `0` | How much further from above that is, in degrees. Below `0` it's from below. |
| `bxt_camera_follow_keep_angle` | `0` | `1` keeps the angle to which you turned the camera with your mouse. With `0`, it goes back when you stop. |
| `bxt_camera_follow_smooth` | `0.2` | How smoothly the camera follows, in seconds. `0` follows every movement exactly. |
| `bxt_camera_follow_steady` | `0` | How much of the up and down in jumps the camera leaves out, from `0` to `1`. With `1`, it stays at the same height while the target jumps. |
| `bxt_camera_follow_level` | `0` | `1` stops all movement up and down. The camera stays at its height, and doesn't turn up or down either. |
| `bxt_camera_follow_wait` | `0` | `1` makes the camera stay still until the target gets into its picture. |
| `bxt_camera_follow_stop` | `1` | What the camera does when the target is out of its view. `0` keeps following, `1` stays where it is, and `2` goes back to where it started. |
| `bxt_camera_follow_stop_time` | `1` | How long the target has to be out of view for that, in seconds. |

New cameras start with the values of these variables. Changing them doesn't change the cameras that are already there.

| Variable | Default | For |
| --- | --- | --- |
| `bxt_camera_default_distance` | `150` | `bxt_camera_follow_distance` |
| `bxt_camera_default_height` | `0` | `bxt_camera_follow_height` |
| `bxt_camera_default_smooth` | `0.2` | `bxt_camera_follow_smooth` |
| `bxt_camera_default_steady` | `0` | `bxt_camera_follow_steady` |
| `bxt_camera_default_level` | `0` | `bxt_camera_follow_level` |
| `bxt_camera_default_wait` | `0` | `bxt_camera_follow_wait` |
| `bxt_camera_default_stop` | `1` | `bxt_camera_follow_stop` |
| `bxt_camera_default_stop_time` | `1` | `bxt_camera_follow_stop_time` |
| `bxt_camera_default_keep_angle` | `0` | `bxt_camera_follow_keep_angle` |

New cameras always start straight behind, so the side and the tilt have no default.

### Videos

These are read when a recording starts. The first four are [what videos have](#what-videos-have), and [Making videos](ENCODER.md) explains the last six in detail.

| Variable | Default | What it does |
| --- | --- | --- |
| `bxt_camera_record_view` | `0` | `0` records the camera's view, `1` the main view, and `2` both in two videos. |
| `bxt_camera_record_hud` | `0` | `1` puts the HUD into the videos, also what other plugins draw. |
| `bxt_camera_record_sound`, `bxt_camera_record_sound_from` | `1`, `0` | The first one turns sound on or off. The second one is whose sounds: `0` the camera's, `1` yours, `2` each view its own. |
| `bxt_camera_record_sound_file` | `0` | `1` saves the sound as a WAV file instead of having it in the video. |
| `bxt_camera_record_fps` | `100` | Frames in a second of the video, from `10` to `240`. |
| `bxt_camera_record_height` | `0` | Makes the video smaller than the game's window, such as `1080` or `720`. `0` is the size of the window, and the video never gets bigger than that. |
| `bxt_camera_record_ffmpeg` | `1` | Uses `ffmpeg.exe` for videos if you [put it in the plugin's folder](ENCODER.md#getting-ffmpeg). With `0`, it's always the encoder of Windows. |
| `bxt_camera_record_encoder` | `auto` | What makes the video: `auto`, `nvenc`, `gpu` or `cpu`. `auto` tries an NVIDIA graphics card, then another one, and then the processor. |
| `bxt_camera_record_codec` | `h264` | `h264` plays everywhere. `h265` looks better at the same size, but doesn't play in every program. |
| `bxt_camera_record_bitrate` | `20` | Size of the video in megabits in a second, from `1` to `200`. More looks better. |
| `bxt_camera_record_quality` | `80` | `1` to `100` keeps the same quality all the time, instead of using the bitrate. |

## Multiple cameras

One camera is always the selected one. The picture and the videos show that one, and all other commands, `bxt_camera_fov` and the settings for following are for it. Every camera keeps its own position, angles, zoom and settings.

When you select another camera, its name is shown in the picture for a moment. The view jumps there, or moves there smoothly with `bxt_camera_select_time`. It goes in a straight line, so it can go through walls.

If you only place one camera, you don't need any of this.

## Several cameras at once

`bxt_camera_grid`, or the button **Camera grid** in the menu, splits your screen between the views of up to four cameras of the map. All of them show the same moment, while you play or while a demo plays, and each one follows and moves along its path on its own. Every view has the name of its camera, and the selected one is orange. All commands and settings are still for the selected camera.

The grid has the first four cameras in the list. To leave one out, select it and turn off **This camera in it**. It needs at least two cameras. With fewer, you see the game with the picture in the corner, and the grid comes back when there are two again.

**To select a camera, click its view.** That needs the pointer: hold the [keybind to use the mouse](MENU.md#playing-while-the-menu-is-open), which is Alt at first, or open the menu if you removed that key. The view under the pointer has an orange frame. This also works when no menu is open or pinned.

`bxt_camera_switch` goes from the grid to the selected camera on the whole screen. When you turn the grid off, you see the game again.

| Variable | Default | What it does |
| --- | --- | --- |
| `bxt_camera_show_grid` | `0` | `1` shows the grid. |
| `bxt_camera_in_grid` | `1` | `0` leaves the selected camera out of the grid. |

- The game draws the level once for every view, so it gets slower with each one.
- A demo only has what was near you while you recorded it. For cameras far away, record it with **Demo recording range** set to everything.
- **The main view** in a video is the grid. **The camera** is still only the view of the selected camera, in the whole window.
- Lines of paths, cones and your crosshair aren't shown in the grid.
- You can control the selected camera inside the grid, and the other ones go on following and moving. If the selected one isn't in the grid, you see its picture in the corner while you control it.
- While you use the freecam, there's no grid.

## What other plugins draw

The views of cameras, the grid and the freecam also show what other plugins draw, such as the boxes, routes and names of hlinspect, also in demos. `bxt_camera_plugin_drawings 0`, or **Plugin drawings** in the menu, turns that off.

Texts that belong to a place in the level need plugin API 8, and a plugin that uses it, such as hlinspect 1.3. Without that, they're only right while a camera covers the whole screen. Their size is the same in small views, so they can cover much of a small picture. In a video of the camera, you have them only with **Record HUD**.

## Camera presets

**New camera** in the menu, or `bxt_camera_add_preset`, adds one of these:

| Preset | What it does |
| --- | --- |
| **Third person** | Follows behind you, and [your mouse turns it](#turning-it-with-the-mouse) right away. |
| **Free camera** | Stays where you are, and you can [fly it](#freecam). |
| **Free camera that follows** | The same, but it always looks at you. |
| **Follow an entity** | Follows behind a monster or object that you [pick with the mouse](#picking-an-entity). |
| **Watch an entity** | The same, but it stays where you are and only turns. |
| **Follow your projectiles** | Follows behind [what you shoot and throw](#following-projectiles). |

You can click a preset, or press its number in the list. To make your own, set up a camera the way you like it, and choose **Save as a preset** at the end of the list. It saves the zoom, what the camera follows and how, and its settings for following and switching, but not its place. If the camera follows a monster or an object, the preset is for the one that you pick when you use it. Your presets are in `kinds.txt` in the plugin's folder, and **Remove preset** removes the selected one. The presets that come with the plugin don't have that button.

Before version 2.54, these were called kinds of cameras. The commands `bxt_camera_add_kind`, `bxt_camera_save_kind` and `bxt_camera_remove_kind` still work.

## Switching by itself

The plugin can select the next camera for you, while you play, while a demo plays, and while you record a video. A video goes on without a cut. Every camera has its own settings for it, in the part **Automatic switching** of its settings in the menu. The most important one is **Next camera comes**, or `bxt_camera_auto_when`:

| Value | When the next camera comes |
| --- | --- |
| `0` Never | This camera stays until you select another one. |
| `1` After some seconds | After `bxt_camera_auto_seconds`. |
| `2` After it first sees you | The same, but the time starts when the camera sees you for the first time. Until then it waits for you. |
| `3` When it doesn't see you | When you were out of the camera's view for `bxt_camera_auto_lost` seconds. Then it's the nearest camera that sees you, like on TV. If none does, it's one that moves behind you, and otherwise the camera stays. |
| `4` At the end of its path | When the camera gets to the last point of its [path](#moving-along-a-path). Without a path, it stays. |

In a demo, you can also choose the exact [moments](#at-moments-of-a-demo).

- When a demo starts, or starts again because you went back to an earlier place, the first camera in the list gets selected, so it looks the same every time. This only happens if one of the cameras switches by itself or has a moment. While you have the menu open on the tab for cameras, it only happens when the demo starts from its beginning.
- If it stops at one camera, that one is probably set to **Never**, which is the default for new cameras. `bxt_camera_status` tells what the selected camera waits for, and the last cameras that were selected and why.
- The menu only shows the settings that the selected camera uses. At its bottom is what the setting under the pointer does.
- **Use for all cameras** gives these settings of the selected camera to the other ones. **Use for this camera** brings back the default settings, and **Default for new cameras: Use these settings** makes them the default for new cameras. That one needs a second click, where it says **Click again**.
- A camera sees you if you are in its picture and there's no wall in between. A camera that looks at you turns to you, so only walls count.
- `bxt_camera_select_time` is for a smooth move to the next camera instead of a cut.
- Nothing switches while you fly a camera.
- While you use the menu on the tab for cameras, the selected camera stays, so you can change its settings. When you haven't touched the mouse or a key for 3 seconds, the cameras switch again, also with the menu open. While a video is recorded, the menu doesn't stop them.
- You can still select a camera yourself, and the time starts again.
- The time stands still while the game or the demo is paused.
- A camera that waits for you with `bxt_camera_follow_wait 1` goes back to its place when the next one comes.

### At moments of a demo

This is for videos where you want to decide the cuts. It also works together with the settings above: a camera with **Never** stays until the next moment.

1. Play the demo and add your cameras. Pause where a camera should start, for example with the timeline.
2. Select the camera, and click **Switch to this camera** in the part **Automatic switching** or run `bxt_camera_auto_moment`. One camera can have many moments.
3. Close the menu and play the demo. If you go to another place in it, the right camera gets selected there too.

That part of the menu also shows the moments of the selected camera, and a click on one removes it. They are saved with the camera. If the [save is for the demo](#saves), they are only used in that demo. Otherwise, they are used in every demo on that map.

## Moving along a path

A camera can move smoothly through points that you choose, like on rails. Every point has a place, angles, a zoom and a time.

**In a demo**, the camera moves with the time of the demo:

1. Pause the demo where the camera should start.
2. Fly the camera or the [freecam](#freecam) to a place, and press **New point** in the menu or run `bxt_camera_path_add`.
3. Let the demo go on, or move in it, and pause again. Fly the camera to the next place, and add another point.
4. Go back in the demo and watch. The camera is always where it should be at that time, also when you pause or use the timeline.

To change a point, click it on the tab **Path**. The demo goes to its time and the camera to its place. Fly the camera somewhere else and press **Move point**. After you fly the camera or put it somewhere else, it stays there until the demo goes on.

**To move a point with the mouse, drag it in the level.** That needs the [pointer](MENU.md#playing-while-the-menu-is-open): hold Alt while a menu is pinned or open. The point under the pointer gets an orange frame with its number.

- It stays as far away from you as it is. While you hold it, the mouse wheel moves it farther away or closer.
- Its angles, zoom and time stay the same. **Undo** takes the move back.
- A click without moving the mouse only makes it the current point, which is the green one that **Move point** and **Remove point** are for.
- This works in your view, with the freecam, and in the camera's view if that shows the campath. It doesn't work in the grid, which has no lines, or if the camera is locked.

**In the game**, the camera needs the seconds between the points instead. Fly to a place, add a point, fly to the next one, and so on. **New point after** is for the points that you add next, and **Seconds to point** changes the last one that you added or clicked. **Play path** starts it.

- It turns the shorter way around, and it starts and stops softly at the ends of the path.
- With the same place twice, the camera stands still for the time between these points.
- **At the end** chooses what happens after the last point: the camera stays there, the next camera comes, or the path starts again. If the last point is where the first one is, it goes around and around without stopping.
- If the camera also [looks at something](#following), it moves along the path and turns to it. A camera that moves behind something can't have a path.
- The line in the level is the path of the selected camera. The camera's picture only has it if you turn that on in the options. The green point is the one that you added or clicked last, and the short line at a point shows where the camera looks there.
- A path is saved with its camera. A path from a demo is used in every demo on that map, so [save it for the demo](#saves).
- A path with the times of a demo can also be played in the game, with the same seconds between its points.

## Locking a camera

A locked camera can't be placed somewhere else, flown, moved behind something, or removed, until you unlock it with the lock next to its name, or with `bxt_camera_lock`. Loading a save still replaces it. A camera that moves behind something can't be locked, so it has no lock. It can still turn to look at something, and when that stops, it looks where it did when you locked it. You can still change its settings. Locked cameras are saved as locked.

## Following

Every camera can follow something else. `bxt_camera_list` shows what each one does.

- **`look`** is the default. The camera stays in its place and turns to the target.
- **`behind`** goes where the target goes. It moves closer if there's a wall in between, but doors and other moving parts don't count as walls. `bxt_camera_set` stops it.
- With `aim`, stand in front of a monster, look at it, and run `bxt_camera_follow aim`. While you control the camera, it's what the camera looks at.
- If the target is gone, for example because a monster was removed, the camera stays where it was.
- The server also sends the target when it's far away from you and the camera. In a demo, the camera can only follow what's in the demo.
- With `bxt_camera_follow_steady 1`, the camera doesn't go up and down while you jump or bunnyhop. It still follows you to higher and lower places, and when you go up further than a jump.
- With `bxt_camera_follow_level 1`, the height and the tilt that the camera has at that moment stay, so `bxt_camera_follow_height` does nothing. To change them, turn it off.
- With `bxt_camera_follow_wait 1`, the camera starts when the middle of the target is in its picture and no wall is in between. Doors don't count as walls. After that it keeps following, also behind walls, unless `bxt_camera_follow_stop` changes that. When a level loads, also when a demo starts again or goes back, the camera returns to its place and waits again. That place is also the one that is saved.
- With `bxt_camera_follow_stop 1` or `2`, the camera stops following when the target is behind a wall or outside of the picture for as long as `bxt_camera_follow_stop_time`. A short time behind a pillar doesn't stop it. With both, it follows again when the target gets back into its picture. A camera that went back only sees what's in front of its starting place.
- What a camera follows is saved with it. For an entity, that's its number and model. After loading, the camera waits until that entity is there, so it may wait forever if the monster is gone.

### Picking an entity

There are three ways to choose what a camera follows:

- **With the mouse:** Choose **Pick an entity** in the settings of the camera, one of the presets **Follow an entity** and **Watch an entity** in the menu, or `bxt_camera_follow pick`. The menu closes, and everything that you can pick gets a frame. The one that a click takes has an orange frame with its name. You don't have to be exactly on it.
- **With the mouse wheel:** If several are close together, turn the wheel while you pick. It goes from the one at the pointer to all others on the screen, also to doors and other parts of the level below the pointer. Then click, wherever the pointer is.
- **By aiming:** Choose **Aim at an entity** in the settings of the camera, or use `bxt_camera_follow aim`. The presets do this too if you use them with a keybind or in the console while the menu is closed.

Every camera remembers its last entity until you close the game or load a save of your cameras, so **Follow** goes back to that one. If you never picked one for this camera, it follows nothing there until you do. Only the entity that a camera follows is saved with it.

A right click or Esc stops picking and changes nothing. You can still walk in the meantime. If the menu was open before, it comes back after that.

Picking works in your own view, in a camera's view on the whole screen, in its picture in the corner, and in the grid. It doesn't work in a camera's view on the whole screen while that camera is recorded. What's behind a wall can't be picked.

### Following projectiles

With `bxt_camera_follow projectiles behind`, or the preset **Follow your projectiles**, the camera flies behind your rockets, crossbow bolts, hornets, hand grenades, grenades of the MP5, satchel charges and snarks. It also knows the spores, shock beams and penguins of Opposing Force. With `look`, it stays in its place and watches them.

- The camera stays where it is until you shoot, and stays at the last place when the projectile is gone. If **When out of view** is **Goes back**, it returns to where it started instead.
- If you shoot again while the first projectile still flies, the camera stays with the first one. It goes to a new one as soon as the first one is gone or lies still for half a second.
- What monsters and other players shoot doesn't count. If the game doesn't tell who shot something, the plugin takes what starts near you.
- In a demo, it follows what the player in the demo shoots, as far as the demo has it.

### Turning it with the mouse

With `bxt_camera_orbit` or **Turn with mouse** in the menu, your mouse turns a camera that moves behind you, like in most third person games. It works best with the camera on the whole screen, with `bxt_camera_switch`.

- You can still move, and the camera keeps following you with the same distance and settings.
- When you walk, shoot or use something, you turn to where the camera looks. While you stand still, you can look at yourself from all sides. With `bxt_camera_orbit_player 0`, you always keep looking the same way, and your keys move you in that direction.
- When you stop, the camera turns back behind you. With `bxt_camera_follow_keep_angle 1`, it stays at that angle instead, and `bxt_camera_save_all` saves it.
- In demos, only the camera turns, also while the demo is paused.
- If the camera follows a monster or something else, you can turn it around that, and you don't turn yourself.
- With `bxt_camera_follow_level 1`, it only turns sideways.
- If the camera can be turned, you can also do it [in the menu](#turning-it-in-the-menu).
- While the camera waits for its target or has lost it, the mouse is for you.

### The crosshair in third person

You shoot from your own eyes and not from the camera, so the middle of the screen isn't where you hit. While the camera covers the whole screen, the plugin moves the crosshair to what you would really hit, such as a wall or a monster. It isn't drawn if that is behind the camera, for example when you look at yourself from the front.

- The crosshair moves when something comes between you and what you aimed at. The camera sees that from another place than you do.
- Weapons don't always hit exactly there, because of their spread, and things that you throw fall down.
- In demos, the plugin only knows about the level and roughly about monsters, but not about doors.
- While you fly the camera, the crosshair is in the middle.
- Both crosshairs move: the game's own one, and `bxt_cross` of Bunnymod XT with your colors and sizes.
- If the plugin can't move the game's crosshair in your version, it draws the same picture itself. It draws a simple white one until it knows the picture, which is after you change your weapon.
- If the crosshair is in the wrong place, stand still in third person, run `bxt_camera_status` and look at the line that starts with `Crosshair`.

### Distance with the mouse wheel

Choose a key for **Hold and scroll to zoom** in the options, under **Keybinds** and **Cameras**. Hold it and turn the mouse wheel to bring a camera behind you closer or further away. For other cameras, the same zooms. Without the key, the wheel does what it normally does in the game.

## Freecam

**Freecam** in the menu, or `bxt_camera_freecam`, lets you fly around with a temporary camera on the whole screen. It starts where you look from. When you stop, your view glides back, and the camera is gone.

- You fly with your normal keys and mouse: the movement keys fly where the camera looks, jump goes up, duck goes down, and the walk key slows down. It goes through walls.
- The mouse wheel with Alt zooms.
- `bxt_camera_place_last` or **Place last preset** leaves a camera where you are, and you go on flying. **New point** adds a point to the [path](#moving-along-a-path) of the selected camera there.
- You can record a video of what the freecam sees.
- The player stands still in the meantime, and keeps ducking if they were ducking before, but monsters can still attack them. You control the player again when you load a save or change the map.

## Controlling a camera

`bxt_camera_control`, or **Control camera** in the menu, lets you fly the selected camera to another place, with the same keys as the freecam. Its view stays in the picture, so a bigger one makes it easier, for example with `bxt_camera_size 1` or `bxt_camera_switch`.

You can also fly a camera that follows something. It doesn't follow while you fly it, so you can look around freely.

- With `behind`, it goes back behind the target when you stop.
- With `look`, it stays where you flew it, and looks at the target again.

### Turning it in the menu

Hold MOUSE3 and move the mouse to turn the selected camera while you use the menu or a pinned one. You can choose another key in the options, under **Keybinds** and **Hold to turn camera**.

- With a camera that moves behind something, this turns it around its target until you let go.
- A camera that looks at something turns by itself, and a locked one can't be turned.
- If the camera moves along a path in a demo, pause the demo first.

## Seeing the cameras in the level

Your cameras are drawn in the level with a cone that shows what they see. The selected one is orange and the others are blue. **View and control** in the options has these:

| Option | What it does |
| --- | --- |
| **Show cameras in the map** | Shows none, only the selected one, or all of them. |
| **Cones end** | **At the walls** draws the whole area that a camera sees, with a line around it on the walls and the floor. Doors and other moving things don't stop the lines. |
| **Line from the middle** | A line to the point that the camera looks at, with a small cross at its end. |

**To select a camera, click it or its cone in the level** with the [pointer](MENU.md#playing-while-the-menu-is-open), which needs a pinned or open menu. The one under the pointer gets an orange frame with its name.

A camera on a path is drawn where it is now. One that moves behind something is only there while it's selected. Videos never have the cones and lines, and while you record the main view, they aren't on your screen either.

## Saves

A save has all cameras that are there now, with their settings and paths, under a name that you choose. The tab **Saves** has all of them. `bxt_camera_saves_menu` opens it.

**Save as new** first asks what the save is for, if a demo plays. A save for a demo or a folder comes with a name already filled in, which you can change:

| For | What it means |
| --- | --- |
| **This demo** | The cameras on all maps of this demo. The name is the folder and the demo, such as `Other runs_run_05`. If the demo is in a folder, it's copied next to the save once. The original stays where it is. |
| **The whole folder** | The cameras for all demos of the folder, and of the folders inside it. The name is the one of the folder. No demos are copied. |
| **The map** | The cameras of this map, in the game and in demos that have no save of their own. |

The save then loads by itself when that demo, folder or map starts. When a demo starts, its own save comes first, then the one of its folder, and then the one of the map. While you play [a whole folder](DEMOS.md#playing-a-whole-folder), the folder's save comes before those of its demos. Only one save is used at a time.

| Button | What it does |
| --- | --- |
| **Save as new** | Saves the cameras under a new name. |
| **Load** | Replaces the cameras with the ones of the selected save. For another demo or map, start that first. |
| **Save over it** | Replaces the selected save with the cameras that are there now. |
| **Rename**, **Delete** | Deleted saves go to the recycle bin of Windows. |
| **Open folder** | Opens the folder with the selected save in Windows. |

- **Load automatically** is **Yes** or **No**. Only one save for each map, demo or folder can load by itself, and a new save takes that over.
- **Your saves only change with Save over it.** What you change after saving goes to **Autosave**, and is back the next time. The list then says "(changed)" behind the save. **Load** brings back the save without the changes.
- Without a save for the demo or its folder, new cameras belong to the map. **New cameras are for** in the options under **Demos** changes that.
- A camera that stands somewhere only appears on its map. One that moves behind you is there on every map of the demo.
- If the original of a copied demo is gone, the save has the row **The demo is gone**, and **Put it back** copies it to where it was.
- If you [rename a demo in the menu](DEMOS.md#renaming-and-deleting-demos), its saves stay with it.

The files are in the plugin's folder, so you can also copy and share them:

```
saves\
  maps\c1a0\Long jump.txt
  demos\Other runs_run_05\cameras.txt
                          run_05.dem
  folders\Razzies runs\all cameras.txt
                       maps\c1a0.txt
                       maps\c1a1.txt
```

- A save for a demo or a folder is a folder of its own, with the name of the save. **Rename** renames that folder.
- In a save for a folder, `all cameras.txt` has every camera, and each file in `maps` has the ones of one map. A change in one of them goes into the other one, also when you change a file yourself. If you changed both, the newer file wins. Your changes count the next time the plugin reads the save, for example when a demo of the folder starts.
- **Delete** removes the files with the cameras. The copy of a demo stays.
- Version 2.53 copies the saves of demos and folders from version 2.52 to these places once, and the old files stay. Where a demo or folder had several saves, it takes the one that loads by itself, or else the newest one.
- Older versions had all cameras in `cameras.txt`. They are copied to the saves once, and that file stays as it was.

In a name that you type, the characters `< > : " / \ | ? *` are left out, because Windows and Linux don't allow them in the names of files.

## Recording videos

**Record video** in the menu, or `bxt_camera_record`, starts a video, and the same stops it. The videos are MP4 files in the `videos` folder of the plugin, in the full size of the game's window. You need a camera on the map or the [freecam](#freecam) for this.

### What videos have

You can choose this in the options, under **Cameras** and **Recording**, before you start:

| Option | Values |
| --- | --- |
| **Videos show** | **The camera** is only its view, however small the picture in the corner is. **The main view** is what you see, with the camera's picture in the corner. **Both, in two videos** makes one of each at the same time, both in the full size and with the same length, and without the picture in the corner. |
| **Record HUD** | Whether the videos have the HUD, also what other plugins draw, such as hlinspect. The video of the camera then also has what they draw into the level. Menus of other plugins are in it if they're open. |
| **Sounds in videos** | **None**, **From the camera**, **From the player**, or **Each view its own**, where the video of the camera has its sounds and the main view has yours. |
| **Save sound as** | **Part of the video**, or **A WAV file next to it**. Then the videos have no sound. If each view has its own sounds, there's always a file from the camera and one from the player, also with only one video. |

- The menus of the plugin, the lines of paths and the [cones of cameras](#seeing-the-cameras-in-the-level) are never in a video.
- Two videos at once are more work for the computer. If the game gets too slow, use a smaller `bxt_camera_record_height`, a lower `bxt_camera_record_fps`, or a [graphics card](ENCODER.md#choosing-the-encoder) for making them.

### Names of the files

| | Name |
| --- | --- |
| While you play | The map, `camera` or `player`, and the date, such as `c1a0_camera_2026-12-28_03-23-26.mp4`. The main view and the sounds that you hear are `player`. |
| While a demo plays | The same with the name of the demo instead of the map. While a [folder](DEMOS.md#playing-a-whole-folder) plays, it's the name of the folder. |
| With your own name | `bxt_camera_record run` makes `run_camera.mp4`, without a date. |

If a recording makes more than one file, they get their own folder in `videos`, with the map or the demo and the date, or with your own name.

### Good to know

When a recording starts, the console shows the size, the codec and what makes the video, for example:

```
The video is 2560x1440, H.264, made by NVIDIA H.264 Encoder MFT.
```

- **Sound:** From the camera, sounds near it are loud, and sounds near you are quiet if you are far away. From the player, it's what you hear, also the voice of your suit. What you hear while you play doesn't change. The videos don't have music, the sounds of menus, or effects such as echo.
- **Without the picture:** With `bxt_camera 0` you can record the camera without its picture on your screen.
- **Multiple cameras:** Selecting another camera doesn't stop the recording. The same video continues with the view and the sound of the new camera.
- **Time:** The video follows the time in the game. It waits in the menu, while the game loads, and on maps without a camera.
- **Speed:** While recording, the camera's picture in the corner changes as often as the video, so `bxt_camera_record_fps 30` is easier for a slow computer.
- **Window:** Changing the size of the game's window stops the recording.
- **Crashes:** If the game closes or crashes, a video made by [ffmpeg](ENCODER.md#getting-ffmpeg) has everything until then.
- **Smooth videos of demos:** Set `host_framerate` to the length of a frame, such as `0.016667` for 60 frames in a second, and set it back to `0` after.
