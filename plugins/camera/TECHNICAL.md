# How the camera works

This page explains the inside of the [camera](README.md) for people who want to change it, fix it, or make something similar. You should know a little C++ and how a game draws a frame. [Making videos](ENCODER.md) has its own page.

- [The idea](#the-idea)
- [The files](#the-files)
- [How it gets into the game](#how-it-gets-into-the-game)
- [Drawing the second view](#drawing-the-second-view)
- [Showing what's far away](#showing-whats-far-away)
- [Controlling the camera](#controlling-the-camera)
- [The menu](#the-menu)
- [Following](#following)
- [Recording pictures](#recording-pictures)
- [Recording the main view](#recording-the-main-view)
- [Recording sound](#recording-sound)
- [Demos](#demos)
- [Differences between versions of the game](#differences-between-versions-of-the-game)
- [Testing](#testing)

## The idea

The plugin doesn't have a renderer. The engine can already draw more than one view in a frame, which the game uses for the small window of HLTV spectators. The plugin asks for that at the right moment, and most of its code is about the consequences:

- The HUD, sounds and weapon have to stay those of the player.
- The server only sends what's near the player, and the camera is somewhere else.
- Effects are removed when the player can't see them.
- A demo overwrites the values that ask for a second view.

## The files

The plugin has two parts, the cameras and the demos, each in its own folder. They know little about each other: drawing the camera asks whether a demo is moving to another place, and recording a demo asks `camera.cpp` which entities belong into it. The other folders are for both.

| File | What's in it |
| --- | --- |
| [`plugin.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/plugin.cpp) | Connects the parts: all functions of the game that are hooked, the variables, and the order of things in a frame. |
| [`plugin.hpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/plugin.hpp), [`shared.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/shared.cpp) | What all parts use, such as the variables, and helpers for commands and hooks. |
| [`usage.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/usage.cpp) | Counts what is used, only for testing. To remove it, delete this file, `usage.hpp`, and every line with `usage::`, and make the commands in `plugin.cpp` with `api->command()`. |

### `cameras`

| File | What's in it |
| --- | --- |
| [`camera.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/cameras/camera.cpp) | The state of the views in a frame, and which entities the camera needs. It doesn't call the game directly, so it can be tested without it. |
| [`cameras.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/cameras/cameras.cpp) | The list of cameras on a map, and moving smoothly between them. |
| [`follow.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/cameras/follow.cpp) | Turns and moves a camera with a target. |
| [`view.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/cameras/view.cpp) | Draws the camera's view in the game. |
| [`moving.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/cameras/moving.cpp) | Moves the cameras that follow something. |
| [`projectiles.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/cameras/projectiles.cpp) | Finds what the player shoots and throws. |
| [`setups.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/cameras/setups.cpp) | Loads the save for a map, a demo or a folder when it starts, and keeps changes in the automatic one. |
| [`saves.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/cameras/saves.cpp) | The files with the saves, the copies of demos, and keeping the files by map in step. |
| [`kinds.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/cameras/kinds.cpp) | The presets for new cameras, and `kinds.txt`. |
| [`auto.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/cameras/auto.cpp) | Selects the next camera without the player. |
| [`path.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/cameras/path.cpp), [`paths.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/cameras/paths.cpp) | The way through the points of a path, and moving the cameras along it. |
| [`crosshair.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/cameras/crosshair.cpp) | Where the player aims in the camera's view. |
| [`pick.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/cameras/pick.cpp) | Choosing what a camera follows with the pointer. |
| [`click.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/cameras/click.cpp) | Clicking cameras in the level, and dragging the points of a campath. |
| [`control.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/cameras/control.cpp) | Flying a camera with the player's keys and mouse, and turning it in the menu. |
| [`freecam.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/cameras/freecam.cpp) | The temporary camera. |
| [`cones.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/cameras/cones.cpp) | The lines for the cameras in the level. |
| [`commands.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/cameras/commands.cpp), [`camera_page.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/cameras/camera_page.cpp), [`path_page.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/cameras/path_page.cpp), [`saves_page.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/cameras/saves_page.cpp) | The commands for cameras, and the tabs for them, their paths and the saves in the menu. |
| [`saved.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/cameras/saved.cpp) | The lines for cameras in the files, and reading the old `cameras.txt`. |

### `demos`

| File | What's in it |
| --- | --- |
| [`demos.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/demos/demos.cpp) | Finds demos, also in folders, and reads their map and length from the start of the file. |
| [`playback.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/demos/playback.cpp) | Finds the engine's clock, and pauses and moves demos with it. |
| [`times.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/demos/times.cpp) | Reads from a demo's file when its levels start, and how the time in a level goes with the time in the demo. |
| [`player.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/demos/player.cpp) | The commands for that, the speed, and playing a whole folder. |
| [`files.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/demos/files.cpp) | Renames and deletes demos, and opens the game's folder. |
| [`stop_sounds.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/demos/stop_sounds.cpp) | Stops the sounds when a demo loads a level. The function for that is the one that the engine gives to its command `stopsound`. |
| [`recorder.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/demos/recorder.cpp) | Records demos, also with what the game wouldn't put there. |
| [`demo_page.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/demos/demo_page.cpp) | The tab for demos in the menu. |

### `menu`, `video` and `game`

| File | What's in it |
| --- | --- |
| [`menu.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/menu/menu.cpp) | The menu, which doesn't know the game either. |
| [`actions.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/menu/actions.cpp), [`help.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/menu/help.cpp) | All buttons with their names, keys and explanations. To rename a button, change it here. |
| [`dropdown.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/menu/dropdown.cpp), [`resize.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/menu/resize.cpp), [`own.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/menu/own.cpp) | More of the same class: what a right click shows, changing sizes, and the player's own menus. |
| [`layout.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/menu/layout.cpp) | Where the pinned menus are, how they snap, and their texts in the variables. |
| [`presets.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/menu/presets.cpp) | Reads and writes `menus.txt`. |
| [`draw.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/menu/draw.cpp), [`symbols.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/menu/symbols.cpp) | Drawing rectangles, and the symbols of the buttons for demos. |
| [`game_menu.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/menu/game_menu.cpp) | Connects the menu with the game and with the tabs of the two parts. |
| [`record.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/video/record.cpp) | The command for recording videos, its settings, and the names of the files. |
| [`capture.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/video/capture.cpp) | Copies pictures from the graphics card, with OpenGL. |
| [`recording.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/video/recording.cpp) | Puts pictures, sound and time together for one or two videos. |
| [`video.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/video/video.cpp) | The thread that converts the pictures and gives them to the encoder. |
| [`sound.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/video/sound.cpp), [`sounds.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/video/sounds.cpp) | Mixes the game's sounds again, as heard from the camera or the player, and finds out about them. |
| [`wave_file.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/video/wave_file.cpp) | Writes the sound to a WAV file. |
| [`mp4.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/video/mp4.cpp), `ffmpeg.cpp`, `process.cpp` | See [Making videos](ENCODER.md#for-developers). |
| [`game.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/game/game.cpp) | What the other files need from the game. |
| [`level_draw.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/game/level_draw.cpp) | Draws lines, such as the path of a camera, into the camera's view. |
| [`hud.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/game/hud.cpp) | Hides the HUD, and moves the crosshair. |
| [`bxt_cross.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/game/bxt_cross.cpp) | Draws `bxt_cross` where the player aims. |
| [`keys.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/game/keys.cpp) | Gets the keys before the game does, for the menu and while a demo plays. |
| [`typing.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/game/typing.cpp) | What the player types with their own keyboard layout, for names and searches. |
| [`mouse.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/game/mouse.cpp), [`pointer.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/game/pointer.cpp) | The mouse in demos, for engines that don't use it there. |

## How it gets into the game

A hook puts a function of the plugin in front of a function of the game. The plugin has two ways to do that, both through the [plugin API](https://github.com/AmRazzie/BXT-Plugins/blob/main/docs/dll-plugins.md#changing-the-game):

- **Functions that Bunnymod XT knows** use `hook_bxt`. Bunnymod XT finds them in the memory of each version of the game, so the plugin has no addresses of its own.
- **Other functions** use `hook`. These are exported by the client library (`HUD_TempEntUpdate`, `CL_CreateMove`, `Demo_ReadBuffer`), or are in the tables of functions that the engine gives to the game (`pfnMessageBegin`, `pfnEmitSound`, `pfnEmitAmbientSound`, `EV_PlaySound`, `EV_StopSound`, `pfnSetCrosshair`).

| Function | What the plugin uses it for |
| --- | --- |
| `V_CalcRefdef` | Asking for the camera's view, and filling in its position |
| `R_SetFrustum` | The field of view, and [asking again in demos](#the-camera-in-demos) |
| `R_DrawParticles` | No particles in the empty view, and the same for demos |
| `R_DrawViewModel`, `R_PreDrawViewModel` | No weapon in the camera's view |
| `V_FadeAlpha` | No screen fade in the camera's view |
| `HUD_DrawTransparentTriangles` | Leaving out what Bunnymod XT and other plugins draw |
| `HUD_AddEntity`, `HUD_TempEntUpdate` | Keeping far entities and effects for the camera |
| `AddToFullPack` | Getting far entities from the server |
| `HUD_Redraw`, `HUD_Frame` | Cleaning up after all views, and the copy of the picture while recording |
| `DrawCrosshair` | Hiding and moving the crosshair |
| `CL_CreateMove` | Moving the camera instead of the player |
| `S_StartDynamicSound`, `pfnEmitSound`, `pfnEmitAmbientSound`, `EV_PlaySound`, `EV_StopSound` | The sound of the videos |
| `pfnMessageBegin`, `Demo_ReadBuffer` | Far effects and sounds in demos |
| `Host_FilterTime`, `Cbuf_AddText`, `Cbuf_Execute` | Pausing and moving demos |
| `Key_Event`, `HUD_Key_Event` | Using keys while a demo plays |
| `HUD_Init`, `HUD_VidInit`, `HUD_Shutdown` | New client libraries, new levels, and closing the game |

If a function is missing in a version of the game, only the feature that needs it is off. `bxt_camera_place` prints which ones.

## Drawing the second view

The engine calls `V_CalcRefdef` to get the position, angles and size of a view, draws it, and starts over if `nextView` is set in the parameters. So with a camera, every frame has three views:

| | `nextView` | `onlyClientDraw` | What it is |
| --- | --- | --- | --- |
| 1. Player | `1`, set by the plugin | `0` | The normal view. The plugin remembers its position and angles. |
| 2. Camera | `1` | `0` | The camera's position, angles and rectangle. |
| 3. Restore | `0` | `1` | The player's values again, with nothing drawn. |

The third view is there because the engine and the game keep using the values of the last view after drawing, for example for the direction of sounds and for the HUD. Without it, you would hear the level from the camera.

What else has to be right:

- **Clearing the screen:** The engine clears the whole window for each view, which would remove the player's one. OpenGL's scissor test limits it to the rectangle of the picture. In the third view the scissor rectangle is empty, so nothing gets through.
- **Field of view:** The engine keeps it in its own variable, `scr_fov_value`. The plugin changes it in `R_SetFrustum`, and puts it back when the camera's view is over. The engine also uses it to skip what's outside of the view, so changing only the drawing would leave holes.
- **Weapon:** The model of the weapon is taken away during the camera's view and given back after it.
- **The player:** Your own model isn't in the first-person view, so it's added to the list of visible entities for the camera. That list starts empty in every frame, so nothing has to be removed.
- **The HUD:** `HUD_Redraw` runs after all views, and ends the camera's part of the frame. For `bxt_camera_hide_hud`, the numbers of `bxt_disable_hud` and `bxt_hud` are different only during this call, and their texts never change, so the console shows what you chose and nothing is saved. The engine draws the crosshair in `DrawCrosshair`. In versions of the game where that isn't found, the number of `crosshair` is `0` instead. `GameHudHidden` tells if the HUD is hidden now, because holding the key for the pointer shows it. That doesn't count during a recording, so it can't get into a video.
- **Texts:** `DrawInfo` writes everything that isn't in the camera's picture, such as that a demo is paused. It's at the top in the middle, away from `cl_showfps`, the health and the ammo, and looks for another place if a menu or the picture is there. New messages should go through it.

`bxt_camera_switch` uses the same three views, but the camera's rectangle is the whole window.

### Multiple cameras

Only the selected camera is drawn, so the views are the same with any number of cameras. Selecting another one changes the position, angles and field of view of the second view in the next frame. A recording doesn't notice it, because it only takes the picture of whatever the second view shows.

With `bxt_camera_select_time` of the new camera, the values in between are calculated for every frame, starting and ending slowly. This uses the real time, or the time of the video while there's a recording, so that it's also smooth in a video that is made slowly.

Switching to the next camera counts the seconds of the game, so it stands still in a pause. While a demo moves forward quickly, a frame has many seconds, and they are split into small steps so that the same cameras get selected as at normal speed. When a demo starts again, the first camera of every map is selected. While the player uses the menu, the selected camera stays, but the plugin still looks if it sees the player, so the next camera comes right after that.

`bxt_camera_fov` is one variable for all cameras. The plugin writes the value of a camera into it when that one gets selected, and keeps the changes for it after that.

### Paths

Between two points of a path, every value is a curve with the third power of the time (a cubic Hermite curve). At a point, the camera has the same speed before and after it, which comes from the way to the points next to it and their times. So there are no jumps, also with very different times. The speed is limited to three times the slower side, because otherwise the camera would go past a point and come back. At the ends of the path, the speed is 0.

In a demo, the time is the one of [the timeline](#the-timeline), but the times in the file aren't perfectly even. So the time of the path goes on with the time of the game, and only slowly corrects the difference. After a bigger difference, for example when the demo goes somewhere else, it's the time of the demo right away.

The line, and the [cones](#cones) of the cameras, are drawn when Bunnymod XT tells the plugins to draw in the level. That's only in the player's view, because the camera's view calls the game's function directly.

With `bxt_camera_path_show_in_picture`, the plugin draws the same lines itself after the camera's view. While a video is recorded, that view is also the picture for the video. So the picture is copied for the video first, and then the line is drawn, and what's in the corner is a second copy. The engine may have changed how it draws by then, so the plugin remembers the matrices and the depth test from the camera's view. That way, walls hide the lines there too.

### Cones

The edges of a cone come from the field of view and the shape of the window. With `bxt_camera_cones_long`, the plugin follows lines from the camera through each of the four edges of its picture, 24 for each one, until they get into a wall. It connects their ends, so the outline goes along the walls. `bxt_camera_ray` does the same with one line from the middle. These lines go through the same tree of planes as the ones for [walls](#following), so doors don't stop them.

## Showing what's far away

A level is divided into small parts, called leaves. For each leaf there's a list of the other leaves that can be seen from it, the PVS. The server only sends the entities that are in the PVS of the player.

### Entities

For every entity, the engine calls the server's `AddToFullPack` with the player's PVS as a list of bits. If the entity isn't in it, the plugin calls the function again with the PVS of the camera, which comes from the engine's own `pfnSetFatPVS`. The engine has only one buffer for that, so the plugin saves the player's list before and puts it back after.

- **The limit:** The engine sends at most 256 entities at once. The plugin first counts what's in the player's PVS and keeps room for all of those, and 32 more. The camera gets what's left, so it can't make something disappear for the player.
- **Only for the camera:** The client now knows entities that the player's view shouldn't have, for example because you could see them through the sky. The plugin remembers which ones it added. `HUD_AddEntity` leaves those out of the player's view, and they are added again for the camera's view.

This only works if the server runs in your own game, and not on someone else's server. It changes what the server sends, but nothing in the game's world: monsters don't move or think differently because of the camera.

### Effects

Explosions, smoke and sparks exist only in the client, as temporary entities. `HUD_TempEntUpdate` gives each one to the engine, and removes it if the engine says that it's not visible. The plugin puts its own function in between, which keeps the effect alive and saves it for the camera's view.

## Controlling the camera

The engine calls `CL_CreateMove` to turn keys and mouse into a command for the server. When you control the camera, the plugin does this:

1. It gives the game the camera's angles instead of the player's, and lets it make the command as usual. So the mouse has your own sensitivity and settings.
2. It takes the new angles for the camera, and gives the player's angles back.
3. It moves the camera with the movement from the command.
4. It removes the movement and the buttons from the command, except for ducking, before the server gets it.

The freecam is a camera that isn't in the list of the map, so it's never saved, switched to, or drawn as a cone. While it's there, the second view shows it instead of the selected camera, on the whole window. When it stops, it moves to the player's view with the same slow start and end as between two cameras, and is removed there.

Turning a camera with `bxt_camera_orbit` uses the first two steps for the angle of the camera around its target. The command keeps its movement and buttons. If there are any and `bxt_camera_orbit_player` is `1`, the player gets the angles of the camera too, the same way as if the mouse had turned them. The camera is a bit higher than the player and looks down, and that part is left out, so that the player looks straight ahead.

### The crosshair

While the camera covers the whole screen, the plugin follows a line from the player's eyes in the direction of their view. It ends at the level or at something solid, which the engine's own `PM_TraceLine` finds. Where that point is on the screen comes from the matrices that OpenGL has while the engine draws the camera's view, so it's also right with settings such as `bxt_fix_widescreen_fov`. If these numbers don't fit the camera, the plugin calculates it from the camera's place, angles and field of view.

- **The game's crosshair:** the plugin gives the engine's `DrawCrosshair` that place instead of the middle. If that function isn't found, or if the engine doesn't call it during 10 HUDs, the plugin sets the number of `crosshair` to 0 without changing its text, and draws the same sprite itself. It knows the sprite from the game's calls of `pfnSetCrosshair`.
- **`bxt_cross`:** Bunnymod XT always draws it in the middle. So its number is 0 during `HUD_Redraw`, and [`bxt_cross.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/game/bxt_cross.cpp) draws the same with the player's `bxt_cross_*` settings.

## The menu

The class for the menu doesn't call the game. It gets a list of settings and actions from [`game_menu.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/menu/game_menu.cpp) and from the page of each part, and gives back what the player chose. So the tests can use the menu like a player, with a pointer and keys.

From plugin API 11, the menu draws with the tools of the plugin system in its units, with the player's colors, and uses the pointer that all menus share (`mouse_show`). The frames and names in the level are still in pixels. Opening the menu takes the pointer once even if it isn't needed yet, which closes the menu of another plugin. From API 12, the plugin tells the plugin system while the whole menu is open (`menu_open`), never for pinned things alone. The system then shows the bar for switching menus, which the menu stays below, and sends `BXT_EVENT_MOUSE_LOST` when another menu opens, also without the pointer. While another menu has the pointer, pinned things don't get it.

While the mouse turns a camera, the shared pointer is hidden, and the mouse is read in the same way as for flying: the game's own function turns something that looks straight ahead, and the plugin divides the angles by the mouse settings to get the movement of the mouse. So it works with every way in which the versions of the game read the mouse, and the player's angles stay the same.

`Key_Event` gives the keys to the menu instead of the engine while the menu is open and the console isn't. The key that was pressed right before `bxt_camera_menu` ran also closes it, so the plugin doesn't need to know the binds. Choosing another key for the menu runs the normal `bind` command.

With the shared pointer, the button menus are also next to the open menu, pinned or not, and the menu has no button grid. One that isn't pinned is put next to the menu, and its place is only kept in memory. The pinned menus are drawn by the same code while the menu is closed. Their places, sizes and order are texts in variables, so the Presets plugin can save them, and a preset in `menus.txt` is a list of these texts. If the player chose a key for the pointer, `Key_Event` only keeps the arrows, Enter, Esc, the wheel and the mouse buttons, while that key is held or a right click kept the pointer. The other keys go through the engine to `HUD_Key_Event`, which knows their binds, so the ones for walking still get to the game.

While a level loads, the game can miss that a key or a mouse button is up again. So a click always counts, even if the last one never ended for the plugin. Only Esc is ignored until it's let go, because holding it to remove a key would otherwise open the game's menu. While the engine handles a key in a demo, it says that no demo plays (see [Keys and mouse](#keys-and-mouse)), so the plugin puts that right for its own code.

## Following

The camera's position is calculated right before its view is drawn, in the second call of `V_CalcRefdef`. At that time the player and all entities are already where they are in this frame, also in a demo, so the camera is never a frame behind them.

- **Smoothness:** Monsters move in steps of a tenth of a second, and the game draws their models in between. `DrawnPlace` calculates the same place, because the model would shake in the picture if the camera followed the steps. The player's view also shakes while walking, so the camera follows a smooth version of the target. A normal average would always be late, and a fast target would leave the picture. So the plugin takes the average, and the average of that, and uses the difference between them to make up for the delay. This is known as a double exponential moving average.
- **Jumps:** With `bxt_camera_follow_steady`, the camera follows the height of the ground where the target last stood, and how tall it is on average. In the air, that height only changes if the target falls below it, or goes up by more than 64 units, which is the highest jump. After 1.5 seconds in the air, it counts as standing, for example on a ladder. The game says if the player is on the ground, also in demos, but depending on the engine, the value in the air is 0 or -1. The plugin finds out which one from the values it has seen. Until then, and for monsters, it checks if the level is right below the feet. A target that stays at the same height for a tenth of a second also stands, and one that goes down and suddenly up again has landed, even if no frame showed it on the ground.
- **Walls:** For `behind`, the plugin follows a line from the target to the camera through the tree of planes that the level is made of, until it gets into a wall. The camera goes there right away, and slowly back when there's room again. Doors aren't in that tree.
- **Waiting:** With `bxt_camera_follow_wait`, the plugin checks in every frame if the target is inside the angles of the picture, and follows the same kind of line to find walls. The start is a short glide, because the target is still at the edge of the picture.
- **Losing the target:** With `bxt_camera_follow_stop`, the same check runs after every movement of the camera, and the time in the game counts while the target isn't visible. After `bxt_camera_follow_stop_time`, the camera waits as described above, where it is or at the place where it started.
- **Finding the target:** `aim` checks the entities that the game gave to the engine in the last frame. It takes the one closest to the middle of the view, if there's no wall in between. Parts of the level, such as doors, are only used if there's nothing else, because they can be very big.
- **Picking with the pointer:** `ViewAt` gives the view below the pointer, with the engine's matrix from when it was drawn. `pick.cpp` puts the box of every entity from the last frame on the screen with that, and leaves out sprites and what's behind a wall. Those below the pointer come first, the nearest one before the others, then those near it, then parts of the level below it, and then the rest.
- **Clicking in the level:** `click.cpp` uses the same view for the cameras and points that are drawn. Points come first, because they are small. A point that is dragged stays as far in front of the view as it was. To find its new place, the plugin puts three places at that distance on the screen and calculates back from them, so it doesn't need to know how the engine made its matrix.
- **The right entity:** The game uses the number of a removed entity again. So the plugin also remembers the model of the target, and stops if it's another one.
- **Projectiles:** In every frame, `projectiles::Update` looks for their models among the entities that the game gave to the engine. Hand grenades and satchel charges have the same model as the ones for picking up, but only the thrown ones have `MOVETYPE_BOUNCE`. Its `owner` tells if it's the player's. If no projectile ever had the player as its owner, one that starts within 300 units of them counts too. Some models turn around while they fly, so the direction comes from the way that the projectile moved. One that comes into view again while it lies still isn't new, because it has to move first.
- **Far targets:** `AddToFullPack` gets a PVS with every leaf for the target, so the server always sends it.

## Recording pictures

While a video is recorded, the camera's view needs the size of the whole window, but the player's view is already there. So this happens in a frame:

1. The player's view is drawn, and copied to a texture on the graphics card.
2. The camera's view is drawn over the whole window, and copied to another texture.
3. The player's view is put back from its copy.
4. The camera's picture is made smaller if `bxt_camera_record_height` asks for that, and the graphics card starts to send it to the memory.
5. In `HUD_Redraw`, a small copy of the camera's picture is drawn in the corner.

All of that happens before the frame is shown, so you never see it.

**Reading without waiting:** Reading a picture right after drawing would stop the game until the graphics card is done. So there are three buffers (pixel buffer objects), and a picture is only read when it's the oldest of three. By then it's usually ready.

**Time:** The video has a fixed number of frames in a second, but the game doesn't. A clock counts the time in the game. If the game is faster than the video, the camera's view is only drawn when the video needs a new picture. If it's slower, a picture stays for more than one frame of the video. So the video always has the right length.

**After that:** Another thread changes the colors from BGRA to NV12, which is what video encoders use, and sends the pictures to `ffmpeg.exe`, or to the encoder of Windows if there's no ffmpeg. If that is too slow, the game waits, because pictures shouldn't get lost.

```
game's thread:     draw > copy > read from the graphics card > queue
plugin's thread:                                               queue > NV12 > pipe
ffmpeg.exe:                                                                   pipe > encoder > MP4 file
```

## Recording the main view

The main view is what's on the screen, so it's only complete at the end of a frame. The plugin copies the whole screen at one of two moments:

- **With the HUD:** when Bunnymod XT tells the plugins to draw their HUD. By then, the game's HUD is there, and the camera plugin hasn't drawn its menus yet.
- **Without the HUD:** right before the game draws its HUD in `HUD_Redraw`.

If only the main view is recorded, the camera's picture is in the corner like always. For two videos, the frame is the one [above](#recording-pictures), and the picture is drawn in the corner only after the copy of the main view. The lines in the level can't be drawn after the copy, because they need the depth of the level. So they aren't drawn at all while the main view is recorded.

Both videos count their frames with the same clock, so they have the same length. Each one has its own buffers, thread and encoder, and half of the memory for pictures that wait.

**Labels of plugins:** The camera keeps the matrices of every view. After the HUD it calls `draw_labels` once for each, with its own `pTriAPI->WorldToScreen` that puts points into the rectangle of that view, and with the scissor test around it. A view over the whole screen needs no extra call, because the HUD itself uses its matrices.

**The HUD:** With `bxt_camera_record_hud`, the main view is copied after `HUD_Redraw` of Bunnymod XT and all plugins, and the camera plugin draws its own menus after that. For the camera's video, its picture is put on the whole screen again, the HUD is drawn on it a second time and copied, and the screen is put back. `pTriAPI->WorldToScreen` uses the camera's matrices during that, so texts are where the camera sees their place.

## The grid

The views of the grid come after each other in the same way, with `nextView`, between the player's view and the one that restores it. A video of the camera is the first of them, over the whole window. Every camera of the grid has its own values for following and gliding, which are swapped in while it's moved.

`GridCameras` gives no cameras if there's only one, because its view would cover the whole screen. The variable stays on, so the grid comes back with a second camera. `control::enabled` is only about the selected camera, so the code that moves the other ones must not look at it.

A click that isn't on a menu goes to `MenuActions::ClickScreen`, and `GridCameraAt` finds the view at that place.

## Recording sound

The engine only mixes sound for the player's ears, and what's far away isn't even sent. So the plugin has its own small mixer, which only runs for videos:

1. **It learns which sounds start.** `pfnEmitSound` and `pfnEmitAmbientSound` have all sounds of the server, also far ones. `S_StartDynamicSound` has the sounds that only the client starts, such as those of your weapon. Most sounds of the server arrive there a second time, so the same sound within half a second is skipped.
2. **It loads the same files** with the engine's own function, so sounds of mods work too. Sentences, such as those of scientists and soldiers, are put together from their words with `sentences.txt`.
3. **It mixes them for the camera, the player, or both.** The volume gets lower with the distance and the attenuation of the sound, and the two sides depend on the direction, in the same way as in the engine. Moving entities take their sound with them. If two places are needed, the same sounds are mixed two times, with their own strengths. Some sounds, such as the voice of the suit, are only for the player.

Sounds that repeat, such as machines, may have started long before the recording. So the plugin always remembers those, also when it doesn't record.

## Demos

### The camera in demos

A demo has the parameters of `V_CalcRefdef` for every frame. When a demo plays, the engine calls `V_CalcRefdef`, and then replaces everything in the parameters with what's in the demo. That also sets `nextView` back to `0`, so the camera's view would never be drawn.

But the engine looks at `nextView` only after it has drawn the view. So the plugin sets it again while the engine draws, in the first function that it hooks there, `R_SetFrustum` or `R_DrawParticles`. In version 3248 these parameters are on the stack of the function that draws all views, so the pointer is only valid for that time. The plugin forgets it right after.

### Pausing and moving

How far a demo is depends on the engine's clock, which isn't something that Bunnymod XT knows. The plugin finds it like this:

1. `Host_FilterTime` adds the passed time to the clock in every frame. The plugin reads the code of that function and collects all addresses in it that are inside of the engine.
2. It checks their values before and after the function runs. The clock is the one that grows by exactly the passed time, at least 10 times in a row, when no other address does.

- **Pause:** The clock stands still while the engine draws a frame, and has its real value again when the engine checks if it's time for the next one. So the game keeps running, and the camera can move.
- **Speed:** With `bxt_camera_demo_speed`, the clock goes faster or slower all the time. The time of a frame is changed by the same amount, so a video has the speed that you see. The engine's sounds don't use this clock, so they keep their speed.
- **Forward:** The clock goes faster, with smaller steps near the end, and new sounds are skipped.
- **Back:** A demo can't be played backwards. The plugin starts it again with `playdemo`, and goes forward to the right place.

### The timeline

The game only knows the time in the level, which starts at another number in each level, and goes on from a saved game. So the plugin reads the file of the demo once, which takes a few milliseconds for a normal demo:

- A demo is a list of small parts, and each one has its time in the demo. Most have a message from the server.
- When a message starts with `svc_serverinfo` and the name of a map, a new level begins there.
- With every message is also the time in the level, from the parameters of `V_CalcRefdef`. The plugin keeps both times for every tenth of a second.

With that, it can change one time into the other. To go somewhere, it finds the level and the time in it, and then does the same as for forward and back. The same times tell when the demo is about to end, so that it can pause there while the menu is open or the small demo menu is pinned. The game doesn't have to know anything about this, and the file isn't changed.

### Going on after loading

The engine ends a demo when a save is loaded. `recorder.cpp` starts demos with `bxt_autorecord`, and Bunnymod XT then records the next one as soon as the player is in the level again. The engine's `stop` also ends that.

### Recording the whole level

`bxt_camera_demo_everything` changes what the server sends to you while you record a demo:

- **Entities:** The same as for the camera, but with a list in which every leaf is visible. The most important ones come first: near you, near the camera, and then the rest. Only 16 new ones are added at once, because an entity needs much more space the first time.
- **Effects:** The server sends many messages only to players nearby. `pfnMessageBegin` changes those to messages for everyone.
- **Sounds:** They are saved as extra data for the client library, which starts with the letters `BXCS`. The game ignores data that it doesn't know, so these demos also play without the plugin.

### Keys and mouse

While a demo plays, the engine opens the menu for every key. The plugin sets the engine's variable `demoplayback` to `0` only while a key is handled, so that your binds work.

Some engines also ask for the player's movement in demos, and then the camera uses the mouse as described above. If an engine doesn't, the plugin reads the mouse pointer itself.

A demo that starts while a level loads has the command `-mlook`, which turns off looking up and down with the mouse until the player uses `+mlook`. The plugin doesn't let a demo do that.

With `+strafe`, the game walks with the mouse instead of turning. A demo also has that command if the player who recorded it used it, so the plugin leaves it out too. If your own key does it, the plugin makes `m_side` and `m_forward` very big for the moment in which the game reads the mouse. Then it's easy to see in the movement how far the mouse went, and the plugin turns the camera or moves the pointer by that. After that, it asks the game a second time for the movement of the keys alone.

## Differences between versions of the game

The plugin has no list of versions. It checks what the game does, so it can also work in versions that nobody has tested:

| What's different | What the plugin does |
| --- | --- |
| The parameters of `V_CalcRefdef` are a variable of the engine, or on the stack | Checks if the address is inside of the engine |
| The screen fade is drawn in every view, or once after all of them | Checks if `V_FadeAlpha` is called during the views |
| The client library is loaded again | Removes its hooks and makes new ones in `HUD_Init` |
| Some engines tell the game about keys, and others don't | Finds out with the first key, and otherwise looks at the binds |
| The engine's file is encrypted | Nothing. Bunnymod XT and the plugin only look at the memory of the running game. |

`bxt_camera_status` prints some of these, and what happened with the views in the last frame.

## Testing

The parts are separate from the game so that they can be tested without it. The tests in [`tests/camera.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/tests/camera.cpp) have a small fake game that calls the functions in the same order as the engine. They check the views, entities, demos, sounds, videos and the menu. `tests/camera_video.cpp` makes real videos on Windows and reads them back.

```
cmake -B build -A Win32
cmake --build build --config Release
ctest --test-dir build -C Release -V
```

The tests can't show whether the picture looks right, or whether a version of the game works differently than expected. So every change also has to be tried in the real game, with and without a demo, in versions 3248, 4554 and 6153.
