# Camera

Place a camera anywhere in the level, and see what happens there in a corner of your screen while you play. It also shows monsters and objects that are too far away for the game to normally send them to you.

Copy this folder to `bxt_plugins` next to the Bunnymod XT library and run `bxt_plugins_enable 1`. It works with `sv_cheats 0`, and needs a Bunnymod XT library with plugin API 3.

If you have the older camera with a `main.lua`, delete that file. A plugin can't have both.

## Commands

| Command | What it does |
| --- | --- |
| `bxt_camera_place` | Places the camera where you are, looking where you look. Use it again to move the camera. |
| `bxt_camera_set <x> <y> <z> <pitch> <yaw>` | Places the camera at an exact position. `bxt_camera_place` prints this command, so you can copy it to a config file. |
| `bxt_camera_remove` | Removes the camera. |
| `bxt_camera_control` | Lets you fly the camera around instead of moving the player. Use it again to stop. |
| `bxt_camera_switch` | Shows the camera's view on the whole screen instead of the player's view. Use it again to switch back. |
| `bxt_camera_zoom_in`, `bxt_camera_zoom_out` | Zooms in and out by one step. |
| `bxt_camera_save <name>` | Saves the camera's position, angles and zoom. Saving with the same name again replaces it. |
| `bxt_camera_load <name>` | Puts the camera where it was saved. Without a name, it lists the saved cameras of the map. |
| `bxt_camera_demo_pause` | Pauses a demo while it plays, or continues it. |
| `bxt_camera_demo_forward [seconds]`, `bxt_camera_demo_back [seconds]` | Goes forward or back in a demo, by 5 seconds without a number. |
| `bxt_camera_record [name]` | Records the camera's view to a video. Use it again to stop. |

Every map has its own camera. It stays when you load a save or come back to the map, until you close the game or reload the plugin. Save it to keep it for longer.

### Controlling the camera

Use your normal keys and mouse: the movement keys fly where the camera looks, jump goes up, duck goes down, and the walk key slows down. The camera goes through walls. The player stands still in the meantime, and keeps ducking if they were ducking before, but monsters can still attack them. It also stops when you load a save, change the map, or hide or remove the camera.

A bigger picture makes it easier, for example `bxt_camera_size 1`.

### Zooming

One press of a key is one step:

```
bind KP_PLUS "bxt_camera_zoom_in"
bind KP_MINUS "bxt_camera_zoom_out"
```

### Saved cameras

The cameras are in `cameras.txt` in the plugin's folder, which is made when you save the first one, one on each line, so you can also edit, delete and share them. Keep the file when you update the plugin. Every map has its own names, so you can use the same name on many maps.

### Recording

The videos are MP4 files in the `videos` folder of the plugin. Without a name, they get the map and the time. They only have the camera's view, in the full size of the game's window, however small the picture in the corner is. With `bxt_camera 0` you can record without the picture on your screen.

- The sound is what the camera would hear: sounds near it are loud, and sounds near you are quiet if you are far away. What you hear yourself doesn't change. The videos don't have music, the voice of your suit, the sounds of menus, or effects such as echo. `bxt_camera_record_sound 0` records without sound.
- The video follows the time in the game. It waits in the menu, while the game loads, and on maps without a camera.
- While recording, the picture in the corner changes as often as the video, so `bxt_camera_record_fps 30` is easier for a slow computer.
- Changing the size of the game's window stops the recording. If the game closes or crashes, the video has everything until then.
- It also works while you play a demo. For a perfectly smooth video, set `host_framerate` to the length of a frame, such as `0.016667` for 60 frames in a second, and set it back to `0` after. See below for what a demo has.
- `video-encoder.exe` in the folder of the plugin makes the videos, because the game doesn't have enough memory for big ones. It only runs while you record.
- The graphics card makes the video if it can, and otherwise the processor. The console shows which one was used, and why if it wasn't the graphics card. See below for choosing one.
- Recording needs Windows with Media Foundation. The N versions of Windows need the Media Feature Pack for it.

#### Choosing how the video is made

| Variable | Values |
| --- | --- |
| `bxt_camera_record_encoder` | `auto` uses the graphics card, with an NVIDIA one first, and otherwise the processor.<br>`nvenc` only uses an NVIDIA graphics card (NVENC), and `gpu` any graphics card. If that isn't possible, there's no video and the console tells why.<br>`cpu` only uses the processor. |
| `bxt_camera_record_codec` | `h264` plays everywhere. `h265` looks better at the same size, but not every program plays it, and Windows may need the HEVC Video Extensions from its store. |
| `bxt_camera_record_quality` | From `1` to `100`, the video always has this quality, and the file gets as big as it needs to. With `0`, the size comes from `bxt_camera_record_bitrate`. |
| `bxt_camera_record_height` | Makes the video smaller than the game's window, such as `1080` or `720`. `0` is the size of the window, and the video never gets bigger than that. |

For example, this is good for editing the video later:

```
bxt_camera_record_encoder nvenc
bxt_camera_record_quality 80
```

The settings are read when a recording starts. NVENC is used through the encoder that NVIDIA's driver adds to Windows, so there's nothing else to install.

### Demos

A demo only has what the game sent to you while you recorded it, and nothing can add the rest later. Turn on `bxt_camera_demo_everything 1` before you record a demo, and it has the monsters, objects, effects and sounds of the whole level. When you play the demo, you can place the camera anywhere. You don't need a camera while you record.

While a demo plays, you can also fly the camera with `bxt_camera_control`, and move in the demo:

```
bind p "bxt_camera_demo_pause"
bind RIGHTARROW "bxt_camera_demo_forward"
bind LEFTARROW "bxt_camera_demo_back 10"
```

- The camera can still move while the demo is paused. After you close the console or the menu, press any key, such as a movement key, before the mouse turns the camera.
- To go back, the demo starts again and quickly goes to the right place, so it loads the level again and takes longer in long demos. Start the demo with `playdemo <name>` for this.
- A video that you record waits while the demo is paused or moves to another place.
- Your keys work while a demo plays, instead of opening the menu.

About recording demos:

- `bxt_camera_demo_everything` only does something while a demo is recorded. Your own view doesn't change, but the demos are bigger.
- The game can only send 256 entities at once. What's near you comes first, then what's near the camera, and then the rest. In levels with more, some far ones are missing.
- At the start of the demo and after loading, it takes a moment until all of them are there.
- You only hear the far sounds in the videos you record from the demo, not while you play it.
- On Linux, some far effects and sounds are missing.
- Without it, a demo has what's near you, and near the camera if it was placed.

## Settings

| Variable | Default | What it does |
| --- | --- | --- |
| `bxt_camera` | `1` | `0` hides the picture but keeps the camera. |
| `bxt_camera_size` | `0.3` | Size of the picture, as a part of the screen from `0.05` to `1`. |
| `bxt_camera_position` | `topleft` | `topleft`, `topright`, `bottomleft` or `bottomright`. |
| `bxt_camera_fov` | `90` | Field of view of the camera, from `10` to `150`. |
| `bxt_camera_fov_step` | `5` | How much one step of zooming changes `bxt_camera_fov`. |
| `bxt_camera_player` | `1` | Whether the camera shows you. |
| `bxt_camera_far_entities` | `1` | Whether the camera shows entities outside the area you could see from your position. |
| `bxt_camera_demo_everything` | `0` | `1` puts everything in the level into the demos you record, not only what is near you. See below. |
| `bxt_camera_record_fps` | `60` | Frames in a second of the video, from `10` to `240`. |
| `bxt_camera_record_bitrate` | `20` | Size of the video in megabits in a second, from `1` to `200`. More looks better. |
| `bxt_camera_record_quality` | `0` | `1` to `100` for the same quality all the time, instead of the bitrate. |
| `bxt_camera_record_height` | `0` | Height of the video, if it should be smaller than the game's window. |
| `bxt_camera_record_encoder` | `auto` | `auto`, `gpu`, `nvenc` or `cpu`. |
| `bxt_camera_record_codec` | `h264` | `h264` or `h265`. |
| `bxt_camera_record_sound` | `1` | `0` records videos without sound. |
| `bxt_camera_far_effects` | `1` | The same for effects, such as explosions, smoke and sparks. |

## Good to know

- The game draws the level twice, so the FPS is lower while the picture is shown. A smaller picture helps a little.
- Your own view doesn't get the far entities, and the server's monsters don't notice the camera. The game can only send 256 entities at once. Yours come first, so in places with very many the camera may miss some.
- Demos recorded with the camera also have the far entities in them, so they are bigger. While you play a demo, the camera can only show what's in it.
- On a multiplayer server, far effects may still be missing, because the server only sends them to players nearby.
- Particles can move faster while the picture is shown, because the game moves them each time it draws them. This only affects how they look.
- The camera doesn't show what Bunnymod XT and other plugins draw in the world, such as triggers.
- Drawing twice can use more of the game's random numbers, so don't use the camera while making or playing a TAS.
- `bxt_camera_status` prints what the camera did in the last frame. It helps to find out why there's no picture.
- If this version of the game doesn't have something that the camera needs, `bxt_camera_place` says in the console what won't work.
- Far effects and `bxt_camera_control` don't work on Linux yet, because Bunnymod XT can't hook other functions of the game there.
