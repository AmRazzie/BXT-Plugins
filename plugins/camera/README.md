# Camera

Place cameras anywhere in the level and see what happens there in a corner of your screen while you play. You can fly them around, switch between them, let them follow you or a monster, save their places, use them in demos, and record the view to a video. The camera also shows monsters and objects that are too far away for the game to normally send them to you.

- [Installing](#installing)
- [Getting started](#getting-started)
- [The menu](#the-menu)
- [Commands](#commands)
- [Settings](#settings)
- [Using the camera](#using-the-camera)
- [Recording videos](#recording-videos)
- [Demos](#demos)
- [Problems](#problems)
- [Limits](#limits)
- [What the plugin does on your computer](#what-the-plugin-does-on-your-computer)

There are two more pages:

- [The video encoder](ENCODER.md) is about `video-encoder.exe` and how the videos are made.
- [How the camera works](TECHNICAL.md) explains the inside of the plugin, for developers.

## Installing

1. Copy the whole `camera` folder to `bxt_plugins`, next to `BunnymodXT-Plugin.dll`.
2. Run `bxt_plugins_enable 1` in the console.

The plugin is made for versions 3248, 4554 and 6153 of the game, and works with `sv_cheats 0`. It needs a library with plugin API 3.

| File | What it is |
| --- | --- |
| `plugin.dll` | The camera. |
| `video-encoder.exe` | Makes the videos. It only runs while you record. |
| `plugin.json` | The name and version of the plugin. |
| `README.md`, `ENCODER.md`, `TECHNICAL.md` | These pages. |

To update, run `bxt_plugin_unload camera`, copy the new files over the old ones, and run `bxt_plugin_load camera`. Keep `cameras.txt` and `videos`, which are yours. If you have the very old camera with a `main.lua`, delete that file, because a plugin can't have both.

## Getting started

1. Stand where the camera should be, look where it should look, and run `bxt_camera_place`.
2. Walk away. The camera's view stays in the corner.
3. Run `bxt_camera_record` to start a video, and again to stop.

Some keys that are useful:

```
bind F8 "bxt_camera_menu"
bind c "bxt_camera_place"
bind v "bxt_camera_control"
bind n "bxt_camera_next"
bind KP_PLUS "bxt_camera_zoom_in"
bind KP_MINUS "bxt_camera_zoom_out"
```

## The menu

`bxt_camera_menu` opens a menu for adding cameras and changing them. Give it a key, because it doesn't work while the console is open:

```
bind F8 "bxt_camera_menu"
```

Use the mouse, or the keys that are written on the buttons. The same key or Esc closes it. The game goes on behind the menu. Drag the title to move the menu, and it stays there. **Menu position** in the options puts it back next to the camera's picture.

- **On the left** are the cameras of the map. Click one to select it, or use Page Up and Page Down.
- **On the right** are the settings of the selected camera. Drag the sliders, turn the mouse wheel over them, or use the arrow keys. The camera's picture shows the change right away.
- **Position** locks the camera, so that it can't be moved by accident.
- **Switch view** shows the camera on the whole screen, and your own view again after that. **Hide picture** hides the camera's picture.
- **Follows** goes from nothing to you, and then to the monster or object in the middle of your screen, if there is one. So look at it before you open the menu.
- **Out of view** is what the camera does when it can't see its target anymore: it keeps following, stays where it is, or goes back to where it started. **Seconds until then** is how long it waits before that.
- **Use defaults** gives the camera the default settings for following, and **Make default** uses the ones of this camera for all new cameras.
- **Options** has the settings for all cameras, and the defaults themselves. Click it again for the keys.
- **Keys** changes the keys of the buttons, and the key that opens the menu. Click a row and press the new key. If another button has that key, the two are swapped. **Use defaults** on this page brings back the normal keys.
- **Demos** lists the demos in the folder that the game runs from, such as `valve`, with their first map and their length. Click a folder to open or close it. Click a demo to play it, and use the buttons to pause it and move in it. The menu stays open while a demo loads.
- **Record demo** records a demo to the folder `demos`, and the same button stops it.

While you fly a camera, opening the menu stops it until you close the menu.

## Commands

### Placing and viewing

| Command | What it does |
| --- | --- |
| `bxt_camera_place` | Places the selected camera where you are, looking where you look. Use it again to move the camera. |
| `bxt_camera_set <x> <y> <z> <pitch> <yaw>` | Places the camera at an exact position. `bxt_camera_place` prints this command, so you can copy it to a config file. |
| `bxt_camera_remove` | Removes the selected camera, and selects the one before it. |
| `bxt_camera_menu` | Opens and closes [the menu](#the-menu). |
| `bxt_camera_control` | Lets you fly the camera around instead of moving the player. Use it again to stop. |
| `bxt_camera_speed_up`, `bxt_camera_speed_down` | Makes flying the camera faster or slower by one step. |
| `bxt_camera_switch` | Shows the camera's view on the whole screen instead of the player's view. Use it again to switch back. |
| `bxt_camera_zoom_in`, `bxt_camera_zoom_out` | Zooms in and out by one step. |
| `bxt_camera_save <name>` | Saves the selected camera's position, angles, zoom, and how it follows. Saving with the same name again replaces it. |
| `bxt_camera_load <name>` | Gives the selected camera everything that was saved with this name. Without a name, it lists the saved cameras of the map. |
| `bxt_camera_save_all` | Saves all cameras of the map, with the names they have in the list. |
| `bxt_camera_load_all` | Brings back all saved cameras of the map. Cameras with the same name are changed, and the others are added. |
| `bxt_camera_status` | Prints what the camera did in the last frame. It helps to find out why something doesn't work. |

### Multiple cameras

| Command | What it does |
| --- | --- |
| `bxt_camera_add [name]` | Adds another camera where you are, or where the camera is while you control it, and selects it. Without a name, it gets a number. |
| `bxt_camera_select <name>` | Selects a camera, by its name or its number in the list. |
| `bxt_camera_next`, `bxt_camera_previous` | Selects the next camera, or the one before. |
| `bxt_camera_lock` | Locks the selected camera in its place. Use it again to unlock it. |
| `bxt_camera_rename <name>` | Gives the selected camera another name. |
| `bxt_camera_list` | Lists the cameras of the map. |

### Following

| Command | What it does |
| --- | --- |
| `bxt_camera_follow player` | The selected camera stays in its place, and turns to look at you. |
| `bxt_camera_follow aim` | The same with the monster or object that you are looking at. |
| `bxt_camera_follow <number>` | The same with the entity that has this number. |
| `bxt_camera_follow <...> behind` | The camera also moves, and stays behind you or the entity. |
| `bxt_camera_follow off` | The camera stays where it is now. |

### Videos and demos

| Command | What it does |
| --- | --- |
| `bxt_camera_record [name]` | Records the camera's view to a video. Use it again to stop. |
| `bxt_camera_demo_record [name]` | Records a demo to [the folder `demos`](#recording-demos). Use it again to stop. |
| `bxt_camera_demo_pause` | Pauses a demo while it plays, or continues it. |
| `bxt_camera_demo_forward [seconds]` | Goes forward in a demo, by 5 seconds without a number. |
| `bxt_camera_demo_back [seconds]` | Goes back in a demo, by 5 seconds without a number. |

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
| `bxt_camera_select_time` | `0` | How many seconds the view takes to go to another camera that you select, up to `60`. With `0` it jumps there right away. |
| `bxt_camera_player` | `1` | Whether the camera shows you. |
| `bxt_camera_far_entities` | `1` | Whether the camera shows entities, such as monsters and doors, outside the area you could see from your position. |
| `bxt_camera_far_effects` | `1` | The same for effects, such as explosions, smoke and sparks. |

### Following

Every camera has its own values, and these variables are the ones of the selected camera.

| Variable | Default | What it does |
| --- | --- | --- |
| `bxt_camera_follow_distance` | `150` | How far `behind` stays away. |
| `bxt_camera_follow_height` | `40` | How much higher `behind` is than what it follows. |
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

### The menu

| Variable | Default | What it does |
| --- | --- | --- |
| `bxt_camera_menu_speed` | `1` | Speed of the mouse pointer in the menu. |
| `bxt_camera_menu_keys` | | The buttons whose keys were changed in the menu, such as `add=A place=F3`. |
| `bxt_camera_menu_position` | | Where you moved the menu, as a part of the screen, such as `0.5 1`. Nothing puts it next to the camera's picture. |

### Recording

These are read when a recording starts. [The video encoder](ENCODER.md) explains the last five in detail.

| Variable | Default | What it does |
| --- | --- | --- |
| `bxt_camera_record_sound` | `1` | `0` records videos without sound. |
| `bxt_camera_record_fps` | `60` | Frames in a second of the video, from `10` to `240`. |
| `bxt_camera_record_height` | `0` | Makes the video smaller than the game's window, such as `1080` or `720`. `0` is the size of the window, and the video never gets bigger than that. |
| `bxt_camera_record_encoder` | `auto` | What makes the video: `auto`, `nvenc`, `gpu` or `cpu`. `auto` tries an NVIDIA graphics card, then another one, and then the processor. |
| `bxt_camera_record_codec` | `h264` | `h264` plays everywhere. `h265` looks better at the same size, but doesn't play in every program. |
| `bxt_camera_record_bitrate` | `20` | Size of the video in megabits in a second, from `1` to `200`. More looks better. |
| `bxt_camera_record_quality` | `0` | `1` to `100` keeps the same quality all the time, instead of using the bitrate. |

### Demos

| Variable | Default | What it does |
| --- | --- | --- |
| `bxt_camera_demo_everything` | `0` | `1` puts everything in the level into the demos you record, not only what is near you. |

## Using the camera

Every map has its own cameras. They stay when you load a save or come back to the map, until you close the game or reload the plugin. Save them to keep them for longer.

### Multiple cameras

One camera is always the selected one. The picture and the videos show that one, and all other commands, `bxt_camera_fov` and the settings for following are for it. Every camera keeps its own position, angles, zoom and settings.

When you select another camera, its name is shown in the picture for a moment. The view jumps there, or moves there smoothly with `bxt_camera_select_time`. It goes in a straight line, so it can go through walls.

If you only use `bxt_camera_place`, there's just one camera, and you don't need any of this.

### Locking a camera

A locked camera can't be placed somewhere else, flown, moved behind something, replaced by a saved one, or removed, until you unlock it with `bxt_camera_lock` or in the menu. It can still turn to look at something, and when that stops, it looks where it did when you locked it. You can still change its settings. Locked cameras are saved as locked.

### Following

Every camera can follow something else. `bxt_camera_list` shows what each one does.

- **`look`** is the default. You can still fly the camera with `bxt_camera_control`, and it keeps looking at the target.
- **`behind`** goes where the target goes. You can't control the camera then. It moves closer if there's a wall in between, but doors and other moving parts don't count as walls. Placing the camera somewhere stops it.
- With `aim`, stand in front of a monster, look at it, and run `bxt_camera_follow aim`. While you control the camera, it's what the camera looks at.
- If the target is gone, for example because a monster was removed, the camera stays where it was.
- The server also sends the target when it's far away from you and the camera. In a demo, the camera can only follow what's in the demo.
- With `bxt_camera_follow_steady 1`, the camera doesn't go up and down while you jump or bunnyhop. It still follows you to higher and lower places, and when you go up further than a jump.
- With `bxt_camera_follow_level 1`, the height and the tilt that the camera has at that moment stay, so `bxt_camera_follow_height` does nothing. To change them, turn it off, or place the camera again.
- With `bxt_camera_follow_wait 1`, the camera starts when the middle of the target is in its picture and no wall is in between. Doors don't count as walls. After that it keeps following, also behind walls, unless `bxt_camera_follow_stop` changes that. When a level loads, also when a demo starts again or goes back, the camera returns to its place and waits again. That place is also the one that is saved.
- With `bxt_camera_follow_stop 1` or `2`, the camera stops following when the target is behind a wall or outside of the picture for as long as `bxt_camera_follow_stop_time`. A short time behind a pillar doesn't stop it. With both, it follows again when the target gets back into its picture. A camera that went back only sees what's in front of its starting place.
- What a camera follows is saved with it. For an entity, that's its number and model. After loading, the camera waits until that entity is there, so it may wait forever if the monster is gone.

### Controlling the camera

With `bxt_camera_control`, you use your normal keys and mouse: the movement keys fly where the camera looks, jump goes up, duck goes down, and the walk key slows down. The camera goes through walls. A bigger picture makes it easier, for example `bxt_camera_size 1` or `bxt_camera_switch`.

The player stands still in the meantime, and keeps ducking if they were ducking before, but monsters can still attack them. You control the player again when you load a save, change the map, or hide or remove the camera.

### Saved cameras

The saved cameras are in `cameras.txt` in the plugin's folder, one on each line, so you can also edit, delete and share them. Lines from older versions still work. The plugin makes the file when you save the first one. `bxt_camera_save_all` and `bxt_camera_load_all` are for all cameras of a map at once. Every map has its own names, so you can use the same name on many maps.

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

## Demos

A demo only has what the game sent to you while you recorded it, and nothing can add the rest later. Run `bxt_camera_demo_everything 1` before you record a demo, and it has the monsters, objects, effects and sounds of the whole level. When you play the demo, you can place the camera anywhere. You don't need a camera while you record.

### Playing demos

You can place, control and record the camera while a demo plays, and move in the demo:

```
bind p "bxt_camera_demo_pause"
bind RIGHTARROW "bxt_camera_demo_forward"
bind LEFTARROW "bxt_camera_demo_back 10"
```

- The camera can still move while the demo is paused. After you close the console or the menu, press any key, such as a movement key, before the mouse turns the camera.
- To go back, the demo starts again and quickly goes to the right place, so it loads the level again and takes longer in long demos. Start the demo with `playdemo <name>` for this.
- A video that you record waits while the demo is paused or moves to another place.
- Your keys work while a demo plays, instead of opening the menu.

### Recording demos

`bxt_camera_demo_record`, or **Record demo** in the menu, records to the folder `demos` in the folder that the game runs from, such as `valve/demos`. The plugin makes that folder if it's missing. Without a name, the demo gets the name of the map and the time. The game's own `record` command still works and saves where it always did, and the plugin never moves or renames your demos.

- `bxt_camera_demo_everything` only does something while a demo is recorded. Your own view doesn't change, but the demos are bigger.
- The game can only send 256 entities at once. What's near you comes first, then what's near the camera, and then the rest. In levels with more, some far ones are missing.
- At the start of the demo and after loading, it takes a moment until all of them are there.
- You only hear the far sounds in the videos you record from the demo, not while you play it.
- Without it, a demo has what's near you, and near the camera if it was placed.

## Problems

| Problem | What to do |
| --- | --- |
| There's no picture | Check that `bxt_camera` is `1` and that you placed a camera on this map. If it's still missing, `bxt_camera_status` tells more. |
| The console says that something wasn't found or couldn't be hooked | This version of the game doesn't have what the camera needs for that feature. The other features still work. |
| Far monsters are missing in a demo | It was recorded without `bxt_camera_demo_everything 1`. |
| The mouse doesn't turn the camera in a demo | Press a movement key after you close the console or the menu. |
| "There's already a video with this name" | Videos are never replaced. Use another name, or delete the old one. |
| A recording stops, or the processor makes the video | See [the messages of the video encoder](ENCODER.md#messages). |

## Limits

- The game draws the level twice, so the FPS is lower while the picture is shown. A smaller picture helps a little. More cameras don't make it slower, because only the selected one is drawn.
- The server's monsters don't notice the camera. The game can only send 256 entities at once, and yours come first, so in places with very many the camera may miss some.
- On a multiplayer server, far effects may be missing, because the server only sends them to players nearby.
- Particles can move faster while the picture is shown, because the game moves them each time it draws them. This only affects how they look.
- The camera doesn't show what Bunnymod XT and other plugins draw in the world, such as triggers.
- Drawing twice can use more of the game's random numbers, so don't use the camera while making or playing a TAS.
- On Linux, recording videos, far effects and `bxt_camera_control` don't work, and demos miss some far effects and sounds.

## What the plugin does on your computer

- It changes how the game draws, plays sounds and records demos, but only in memory. It doesn't change the game's files.
- It only makes these files, all in its own folder: `cameras.txt` when you save a camera, and the videos in `videos`.
- It starts one program, `video-encoder.exe`, and only when you record. [Its page](ENCODER.md) tells everything it does.
- It doesn't use the internet, and it sends nothing to anyone.
