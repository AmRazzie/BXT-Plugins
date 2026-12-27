# Cameras

This page is about the cameras of the [camera plugin](README.md). They work while you play and while a [demo](DEMOS.md) plays.

- [The tab for cameras](#the-tab-for-cameras)
- [The tab for paths](#the-tab-for-paths)
- [Commands](#commands)
- [Settings](#settings)
- [Multiple cameras](#multiple-cameras)
- [Switching by itself](#switching-by-itself)
- [Moving along a path](#moving-along-a-path)
- [Locking a camera](#locking-a-camera)
- [Following](#following)
- [Controlling the camera](#controlling-the-camera)
- [Saved cameras](#saved-cameras)
- [Recording videos](#recording-videos)

Every map has its own cameras. They stay when you load a save or come back to the map, until you close the game or reload the plugin. Save them to keep them for longer.

Some keys that are useful:

```
bind F8 "bxt_camera_menu"
bind c "bxt_camera_place"
bind v "bxt_camera_control"
bind n "bxt_camera_next"
bind KP_PLUS "bxt_camera_zoom_in"
bind KP_MINUS "bxt_camera_zoom_out"
```

## The tab for cameras

`bxt_camera_menu` opens [the menu](README.md#the-menu). On the tab **Cameras**:

- **On the left** are the cameras of the map. Click one to select it, or use Page Up and Page Down.
- **New camera** asks for the [kind of camera](#kinds-of-cameras) that you want.
- **On the right** are the settings of the selected camera. Drag the sliders, turn the mouse wheel over them, or use the arrow keys. The camera's picture shows the change right away.
- **Position** locks the camera, so that it can't be moved by accident. The key K does the same.
- **Belongs to** chooses if the camera is for the map, or for [a demo or a folder](#cameras-for-demos-and-folders). You can change it while a demo plays.
- **Turn with mouse** lets you [turn a camera](#turning-it-with-the-mouse) that moves behind you with your mouse. The menu closes, unless you can [play while it's open](README.md#playing-while-the-menu-is-open), and the same button stops it. **After turning** chooses if the camera goes back behind you then, or keeps the angle.
- **Angle sideways** and **Angle up, down** are from where the camera sees its target.
- **Hide picture** hides the camera's picture.
- **Switching** has the settings for [switching by itself](#switching-by-itself).
- **Follows** goes from nothing to you, and then to the monster or object in the middle of your screen, if there is one. So look at it before you open the menu.
- **Out of view** is what the camera does when it can't see its target anymore: it keeps following, stays where it is, or goes back to where it started. **Seconds until then** is how long it waits before that.
- **Use defaults** gives the camera the default settings for following, and **Make default** uses the ones of this camera for all new cameras.

The settings for all cameras are on the tab **Options**, on the page **Cameras**. The page **New cameras** has the default settings for following. The buttons at the bottom are [the same on every tab](README.md#the-menu).

While you fly a camera, opening the menu stops it until you close the menu. With a key for [playing while it's open](README.md#playing-while-the-menu-is-open), you can go on flying.

## The tab for paths

The tab **Path** is for [moving a camera along a path](#moving-along-a-path). `bxt_camera_path_menu` opens the menu with it.

- **On the left** are the same cameras, and **on the right** is the path of the selected one, with its points at the end. Click a point to go there.
- **New point** adds one where the camera is. **Move point** puts the point that you added or clicked last where the camera is now, and **Remove point** removes it.
- **Remove path** removes all points. It has no key, so that it isn't pressed by accident.
- The page **Path** on the tab **Options** has the line in the level, and the same line in the camera's picture.

## Commands

### Placing and viewing

| Command | What it does |
| --- | --- |
| `bxt_camera_place` | Places the selected camera where you are, looking where you look. Use it again to move the camera. |
| `bxt_camera_set <x> <y> <z> <pitch> <yaw>` | Places the camera at an exact position. `bxt_camera_place` prints this command, so you can copy it to a config file. |
| `bxt_camera_remove` | Removes the selected camera, and selects the one before it. |
| `bxt_camera_control` | Lets you fly the camera around instead of moving the player. Use it again to stop. |
| `bxt_camera_orbit` | Lets you [turn the camera with your mouse](#turning-it-with-the-mouse) while it follows behind something and you keep playing. Use it again to stop. |
| `bxt_camera_speed_up`, `bxt_camera_speed_down` | Makes flying the camera faster or slower by one step. |
| `bxt_camera_switch` | Shows the camera's view on the whole screen instead of the player's view. Use it again to switch back. |
| `bxt_camera_zoom_in`, `bxt_camera_zoom_out` | Zooms in and out by one step. |
| `bxt_camera_save <name>` | Saves the selected camera's position, angles, zoom, and how it follows. Saving with the same name again replaces it. |
| `bxt_camera_load <name>` | Gives the selected camera everything that was saved with this name. Without a name, it lists the saved cameras of the map. |
| `bxt_camera_save_all` | Saves all cameras of the map, with the names they have in the list, and the cameras of demos and folders. |
| `bxt_camera_load_all` | Brings back all saved cameras of the map. Cameras with the same name are changed, and the others are added. |
| `bxt_camera_record [name]` | [Records the camera's view](#recording-videos) to a video. Use it again to stop. |
| `bxt_camera_status` | Prints what the camera did in the last frame. It helps to find out why something doesn't work. |

### More than one camera

| Command | What it does |
| --- | --- |
| `bxt_camera_add [name]` | Adds another camera where you are, or where the camera is while you control it, and selects it. Without a name, it gets a number. |
| `bxt_camera_add_kind <kind>` | Adds a camera of this [kind](#kinds-of-cameras). Without a name, it lists the kinds. |
| `bxt_camera_save_kind <name>` | Saves the settings of the selected camera as a kind. |
| `bxt_camera_remove_kind <name>` | Removes a kind that you saved. |
| `bxt_camera_select <name>` | Selects a camera, by its name or its number in the list. |
| `bxt_camera_next`, `bxt_camera_previous` | Selects the next camera, or the one before. |
| `bxt_camera_auto_copy` | All cameras of the map [switch like the selected one](#settings-for-switching). |
| `bxt_camera_auto_moment [time]` | The selected camera [gets selected at this time of a demo](#at-moments-of-a-demo), such as `65` or `1:05`. Without a time, it's the one of the demo now. |
| `bxt_camera_auto_moment_remove <time \| all>` | Removes the moment that is the nearest to this time, or all moments of the selected camera. |
| `bxt_camera_lock` | Locks the selected camera in its place. Use it again to unlock it. |
| `bxt_camera_rename <name>` | Gives the selected camera another name. |
| `bxt_camera_list` | Lists the cameras of the map. |
| `bxt_camera_belongs_to <map \| demo \| folder>` | Chooses what the selected camera [belongs to](#cameras-for-demos-and-folders). |

### Following something

| Command | What it does |
| --- | --- |
| `bxt_camera_follow player` | The selected camera stays in its place, and turns to look at you. |
| `bxt_camera_follow aim` | The same with the monster or object that you are looking at. |
| `bxt_camera_follow <number>` | The same with the entity that has this number. |
| `bxt_camera_follow <...> behind` | The camera also moves, and stays behind you or the entity. |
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
| `bxt_camera_size` | `0.3` | Size of the picture, as a part of the screen from `0.05` to `1`. |
| `bxt_camera_position` | `topleft` | `topleft`, `topright`, `bottomleft` or `bottomright`. |
| `bxt_camera_fov` | `90` | Field of view of the selected camera, from `10` to `150`. |
| `bxt_camera_fov_step` | `5` | How much one step of zooming changes `bxt_camera_fov`. |
| `bxt_camera_speed` | `1` | How fast the camera flies, from `0.1` to `20`. `2` is twice as fast as normal. |
| `bxt_camera_orbit_player` | `1` | What you do while the mouse turns the camera. With `1`, you turn to where the camera looks when you move, shoot or use something. With `0`, only the camera turns. |
| `bxt_camera_crosshair` | `1` | While the camera covers the whole screen, the crosshair shows [where you aim](#the-crosshair-in-third-person). `0` leaves it in the middle. |
| `bxt_camera_player` | `1` | Whether the camera shows you. |
| `bxt_camera_far_entities` | `1` | Whether the camera shows entities, such as monsters and doors, outside the area you could see from your position. |
| `bxt_camera_far_effects` | `1` | The same for effects, such as explosions, smoke and sparks. |
| `bxt_camera_default_belongs_to` | `map` | What new cameras belong to: `map`, `demo` or `folder`. Without a demo it's always the map. |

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
| `bxt_camera_select_time` | `0` | How many seconds the view takes to go to this camera when it gets selected, up to `60`. With `0` it jumps there right away. | `bxt_camera_default_select_time` |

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
| `bxt_camera_path_show_in_picture` | `0` | `1` shows the line in the camera's picture too, also when the camera covers the whole screen. Videos that you record never have it. |

While a demo plays, a path that was made in a demo only uses the two for the line, because it has the times of the demo.

### Settings for following

Every camera has its own values, and these variables are the ones of the selected camera.

| Variable | Default | What it does |
| --- | --- | --- |
| `bxt_camera_follow_distance` | `150` | How far `behind` stays away. |
| `bxt_camera_follow_height` | `40` | How much higher `behind` is than what it follows. |
| `bxt_camera_follow_side` | `0` | From which side `behind` sees the target, in degrees from `-180` to `180`. `90` is from its right side, `-90` from its left side, and `180` from in front of it. |
| `bxt_camera_follow_tilt` | `0` | How much further from above that is, in degrees. Below `0` it's from below. |
| `bxt_camera_follow_keep_angle` | `0` | `1` keeps the angle to which you turned the camera with your mouse. With `0`, it goes back when you stop. |
| `bxt_camera_follow_smooth` | `0.2` | How smoothly the camera follows, in seconds. `0` follows every movement exactly. |
| `bxt_camera_follow_steady` | `0` | How much of the up and down in jumps the camera leaves out, from `0` to `1`. With `1`, it stays at the same height while the target jumps. |
| `bxt_camera_follow_level` | `0` | `1` stops all movement up and down. The camera stays at its height, and doesn't turn up or down either. |
| `bxt_camera_follow_wait` | `0` | `1` makes the camera stay still until the target gets into its picture. |
| `bxt_camera_follow_stop` | `0` | What the camera does when the target is out of its view. `0` keeps following, `1` stays where it is, and `2` goes back to where it started. |
| `bxt_camera_follow_stop_time` | `1` | How long the target has to be out of view for that, in seconds. |

New cameras start with the values of these variables. Changing them doesn't change the cameras that are already there.

| Variable | Default | For |
| --- | --- | --- |
| `bxt_camera_default_distance` | `150` | `bxt_camera_follow_distance` |
| `bxt_camera_default_height` | `40` | `bxt_camera_follow_height` |
| `bxt_camera_default_smooth` | `0.2` | `bxt_camera_follow_smooth` |
| `bxt_camera_default_steady` | `0` | `bxt_camera_follow_steady` |
| `bxt_camera_default_level` | `0` | `bxt_camera_follow_level` |
| `bxt_camera_default_wait` | `0` | `bxt_camera_follow_wait` |
| `bxt_camera_default_stop` | `0` | `bxt_camera_follow_stop` |
| `bxt_camera_default_stop_time` | `1` | `bxt_camera_follow_stop_time` |
| `bxt_camera_default_keep_angle` | `0` | `bxt_camera_follow_keep_angle` |

New cameras always start straight behind, so the side and the tilt have no default.

### Videos

These are read when a recording starts. [Making videos](ENCODER.md) explains the last six in detail.

| Variable | Default | What it does |
| --- | --- | --- |
| `bxt_camera_record_sound` | `1` | `0` records videos without sound. |
| `bxt_camera_record_fps` | `60` | Frames in a second of the video, from `10` to `240`. |
| `bxt_camera_record_height` | `0` | Makes the video smaller than the game's window, such as `1080` or `720`. `0` is the size of the window, and the video never gets bigger than that. |
| `bxt_camera_record_ffmpeg` | `1` | Uses `ffmpeg.exe` for videos if you [put it in the plugin's folder](ENCODER.md#getting-ffmpeg). With `0`, it's always the encoder of Windows. |
| `bxt_camera_record_encoder` | `auto` | What makes the video: `auto`, `nvenc`, `gpu` or `cpu`. `auto` tries an NVIDIA graphics card, then another one, and then the processor. |
| `bxt_camera_record_codec` | `h264` | `h264` plays everywhere. `h265` looks better at the same size, but doesn't play in every program. |
| `bxt_camera_record_bitrate` | `20` | Size of the video in megabits in a second, from `1` to `200`. More looks better. |
| `bxt_camera_record_quality` | `0` | `1` to `100` keeps the same quality all the time, instead of using the bitrate. |

## Multiple cameras

One camera is always the selected one. The picture and the videos show that one, and all other commands, `bxt_camera_fov` and the settings for following are for it. Every camera keeps its own position, angles, zoom and settings.

When you select another camera, its name is shown in the picture for a moment. The view jumps there, or moves there smoothly with `bxt_camera_select_time`. It goes in a straight line, so it can go through walls.

If you only use `bxt_camera_place`, there's just one camera, and you don't need any of this.

## Kinds of cameras

**New camera** in the menu, or `bxt_camera_add_kind`, adds one of these:

| Kind | What it does |
| --- | --- |
| **Third person** | Follows behind you, and [your mouse turns it](#turning-it-with-the-mouse) right away. |
| **Free camera** | Stays where you are, and you can [fly it](#controlling-the-camera). |
| **Free camera that follows** | The same, but it always looks at you. |

You can click a kind, or press its number in the list. To make your own, set up a camera the way you like it, and choose **Another kind** at the end of the list. It saves the zoom, how the camera follows you, and its settings for following and switching, but not its place. Your kinds are in `kinds.txt` in the plugin's folder, and **Remove kind** removes the selected one.

## Switching by itself

The plugin can select the next camera for you, while you play, while a demo plays, and while you record a video. A video goes on without a cut. Every camera has its own settings for it, on the page **Switching** in the menu. The most important one is **The next one comes**, or `bxt_camera_auto_when`:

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
- The page only shows the settings that the selected camera uses. Below the buttons is what the setting under the pointer does.
- **Use for all cameras** on the page gives the settings of the selected camera to the other ones. **Use defaults** and **Make default** are only for the settings of this page while it's open.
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
2. Select the camera, and press **Switch now** on the page **Switching** or run `bxt_camera_auto_moment`. One camera can have many moments.
3. Close the menu and play the demo. If you go to another place in it, the right camera gets selected there too.

The page **Switching** shows the moments of the selected camera, and a click on one removes it. They are saved with the camera. If it [belongs to the demo](#cameras-for-demos-and-folders), they are only used in that demo. Otherwise, they are used in every demo on that map.

## Moving along a path

A camera can move smoothly through points that you choose, like on rails. Every point has a place, angles, a zoom and a time.

**In a demo**, the camera moves with the time of the demo:

1. Pause the demo where the camera should start.
2. Fly the camera to a place, and press **New point** in the menu or run `bxt_camera_path_add`.
3. Let the demo go on, or move in it, and pause again. Fly the camera to the next place, and add another point.
4. Go back in the demo and watch. The camera is always where it should be at that time, also when you pause or use the timeline.

To change a point, click it on the tab **Path**. The demo goes to its time and the camera to its place. Fly the camera somewhere else and press **Move point**. After you fly the camera or put it somewhere else, it stays there until the demo goes on.

**In the game**, the camera needs the seconds between the points instead. Fly to a place, add a point, fly to the next one, and so on. **New point after** is for the points that you add next, and **Seconds to point** changes the last one that you added or clicked. **Play path** starts it.

- It turns the shorter way around, and it starts and stops softly at the ends of the path.
- With the same place twice, the camera stands still for the time between these points.
- **At the end** chooses what happens after the last point: the camera stays there, the next camera comes, or the path starts again. If the last point is where the first one is, it goes around and around without stopping.
- If the camera also [looks at something](#following), it moves along the path and turns to it. A camera that moves behind something can't have a path.
- The line in the level is the path of the selected camera. The camera's picture only has it if you turn that on in the options, and videos never have it. The green point is the one that you added or clicked last, and the short line at a point shows where the camera looks there.
- A path is saved with its camera. A path from a demo is used in every demo on that map, so let the camera [belong to the demo](#cameras-for-demos-and-folders).
- A path with the times of a demo can also be played in the game, with the same seconds between its points.

## Locking a camera

A locked camera can't be placed somewhere else, flown, moved behind something, replaced by a saved one, or removed, until you unlock it with `bxt_camera_lock` or in the menu. It can still turn to look at something, and when that stops, it looks where it did when you locked it. You can still change its settings. Locked cameras are saved as locked.

## Following

Every camera can follow something else. `bxt_camera_list` shows what each one does.

- **`look`** is the default. The camera stays in its place and turns to the target.
- **`behind`** goes where the target goes. It moves closer if there's a wall in between, but doors and other moving parts don't count as walls. Placing the camera somewhere stops it.
- With `aim`, stand in front of a monster, look at it, and run `bxt_camera_follow aim`. While you control the camera, it's what the camera looks at.
- If the target is gone, for example because a monster was removed, the camera stays where it was.
- The server also sends the target when it's far away from you and the camera. In a demo, the camera can only follow what's in the demo.
- With `bxt_camera_follow_steady 1`, the camera doesn't go up and down while you jump or bunnyhop. It still follows you to higher and lower places, and when you go up further than a jump.
- With `bxt_camera_follow_level 1`, the height and the tilt that the camera has at that moment stay, so `bxt_camera_follow_height` does nothing. To change them, turn it off, or place the camera again.
- With `bxt_camera_follow_wait 1`, the camera starts when the middle of the target is in its picture and no wall is in between. Doors don't count as walls. After that it keeps following, also behind walls, unless `bxt_camera_follow_stop` changes that. When a level loads, also when a demo starts again or goes back, the camera returns to its place and waits again. That place is also the one that is saved.
- With `bxt_camera_follow_stop 1` or `2`, the camera stops following when the target is behind a wall or outside of the picture for as long as `bxt_camera_follow_stop_time`. A short time behind a pillar doesn't stop it. With both, it follows again when the target gets back into its picture. A camera that went back only sees what's in front of its starting place.
- What a camera follows is saved with it. For an entity, that's its number and model. After loading, the camera waits until that entity is there, so it may wait forever if the monster is gone.

### Turning it with the mouse

With `bxt_camera_orbit` or **Turn with mouse** in the menu, your mouse turns a camera that moves behind you, like in most third person games. It works best with the camera on the whole screen, with `bxt_camera_switch`.

- You can still move, and the camera keeps following you with the same distance and settings.
- When you walk, shoot or use something, you turn to where the camera looks. While you stand still, you can look at yourself from all sides. With `bxt_camera_orbit_player 0`, you always keep looking the same way, and your keys move you in that direction.
- When you stop, the camera turns back behind you. With `bxt_camera_follow_keep_angle 1`, it stays at that angle instead, and `bxt_camera_save_all` saves it.
- In demos, only the camera turns, also while the demo is paused.
- If the camera follows a monster or something else, you can turn it around that, and you don't turn yourself.
- With `bxt_camera_follow_level 1`, it only turns sideways.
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

Hold Alt and turn the mouse wheel to bring a camera behind you closer or further away. For other cameras, the same zooms. Without Alt, the wheel does what it normally does in the game. You can choose another key in the menu, on the page **Keys** under **Hold it and scroll**.

## Controlling the camera

With `bxt_camera_control`, you use your normal keys and mouse: the movement keys fly where the camera looks, jump goes up, duck goes down, and the walk key slows down. The camera goes through walls. A bigger picture makes it easier, for example `bxt_camera_size 1` or `bxt_camera_switch`.

The player stands still in the meantime, and keeps ducking if they were ducking before, but monsters can still attack them. You control the player again when you load a save, change the map, or hide or remove the camera.

You can also fly a camera that follows something. It doesn't follow while you fly it, so you can look around freely.

- With `behind`, it goes back behind the target when you stop.
- With `look`, it stays where you flew it, and looks at the target again.

## Cameras for demos and folders

A camera normally belongs to the map, and is there whenever you play that map. While a demo plays, you can also give it to the demo, or to the folder that the demo is in:

- A camera of a **demo** is only there while that demo plays.
- A camera of a **folder** is there for every demo in that folder, and in the folders inside it. For demos that aren't in a folder, it's there for all demos.

Choose it with **Belongs to** in the menu or with `bxt_camera_belongs_to`, and then save it with **Save all** or `bxt_camera_save_all`. After that, the camera appears when the demo starts, and goes away when it ends. The cameras of the map stay in the list next to it. When the demo starts, a camera of the demo is selected, or one of the folder if there's none.

- A camera that stands somewhere only appears on the map where you placed it. One that moves behind you is there on every map of the demo.
- Demos are remembered by their folder and name. If you rename or move a demo, its cameras don't appear anymore, until you change the name in `cameras.txt`.

## Saved cameras

The saved cameras are in `cameras.txt` in the plugin's folder, one on each line, so you can also edit, delete and share them. Lines from older versions still work. The plugin makes the file when you save the first one. `bxt_camera_save_all` and `bxt_camera_load_all` are for all cameras of a map at once. Every map has its own names, so you can use the same name on many maps. Demos and folders have their own names too, and their cameras end with `demo "folder/name"` or `folder "folder"` in the file.

## Recording videos

The videos are MP4 files in the `videos` folder of the plugin. Without a name, they get the map and the time. They only have the camera's view, in the full size of the game's window, however small the picture in the corner is. With `bxt_camera 0` you can record without the picture on your screen.

When a recording starts, the console shows the size, the codec and what makes the video, for example:

```
The video is 2560x1440, H.264, made by NVIDIA H.264 Encoder MFT.
```

- **Sound:** The video has what the camera would hear. Sounds near it are loud, and sounds near you are quiet if you are far away. What you hear yourself doesn't change. The videos don't have music, the voice of your suit, the sounds of menus, or effects such as echo.
- **Multiple cameras:** Selecting another camera doesn't stop the recording. The same video continues with the view and the sound of the new camera.
- **Time:** The video follows the time in the game. It waits in the menu, while the game loads, and on maps without a camera.
- **Speed:** While recording, the picture in the corner changes as often as the video, so `bxt_camera_record_fps 30` is easier for a slow computer.
- **Window:** Changing the size of the game's window stops the recording.
- **Crashes:** If the game closes or crashes, the video has everything until then.
- **Smooth videos of demos:** Set `host_framerate` to the length of a frame, such as `0.016667` for 60 frames in a second, and set it back to `0` after.
