# Camera

Place cameras anywhere in the level and see what happens there in a corner of your screen while you play. The plugin has two parts, and you can use one without the other:

| Part | What it's for |
| --- | --- |
| [Cameras](CAMERAS.md) | Placing cameras, flying them around, switching between them, letting them follow you or a monster, saving them, and recording their view to a video. |
| [Demos](DEMOS.md) | Finding and playing demos, pausing them, moving in them, and recording demos that have the whole level. |

Each part has its own page with its commands and settings. There are two more pages:

- [Making videos](ENCODER.md) is about ffmpeg, which makes the videos, and how to choose the way they are made.
- [How the camera works](TECHNICAL.md) explains the inside of the plugin, for developers.

This page is about everything else:

- [Installing](#installing)
- [Getting started](#getting-started)
- [The menu](#the-menu)
- [Problems](#problems)
- [Limits](#limits)
- [What the plugin does on your computer](#what-the-plugin-does-on-your-computer)

## Installing

1. Copy the whole `camera` folder to `bxt_plugins`, next to `BunnymodXT-Plugin.dll`.
2. Run `bxt_plugins_enable 1` in the console, and then `bxt_plugins_load camera`. You only need to do this once.

The plugin is made for versions 3248, 4554 and 6153 of the game, and works with `sv_cheats 0`. It needs a library with plugin API 3.

| File | What it is |
| --- | --- |
| `plugin.dll` | The camera. |
| `plugin.json` | The name and version of the plugin. |
| `README.md`, `CAMERAS.md`, `DEMOS.md`, `ENCODER.md`, `TECHNICAL.md` | These pages. |

To update, run `bxt_plugins_reload camera`, copy the new files over the old ones, and type `y` in the console. Keep `cameras.txt`, `kinds.txt`, `videos` and `ffmpeg.exe`, which are yours. You can delete `video-encoder.exe`, which old versions used. If you have the very old camera with a `main.lua`, delete that file, because a plugin can't have both.

## Getting started

1. Stand where the camera should be, look where it should look, and run `bxt_camera_place`.
2. Walk away. The camera's view stays in the corner.
3. Run `bxt_camera_record` to start a video, and again to stop.

Give the menu a key, and you can do the rest there:

```
bind F8 "bxt_camera_menu"
```

## The menu

The menu has the tabs **Cameras**, **Path**, **Demos** and **Options**. Click a tab or press Tab to change it. What the first three do is on the pages for [cameras](CAMERAS.md#the-tab-for-cameras), [paths](CAMERAS.md#the-tab-for-paths) and [demos](DEMOS.md#the-tab-for-demos).

| Command | What it does |
| --- | --- |
| `bxt_camera_menu`, `bxt_camera_path_menu`, `bxt_camera_demo_menu`, `bxt_camera_options_menu` | Opens and closes the menu on the tab for cameras, paths, demos or options. If another tab is open, it changes the tab. |

These need a key, because the menu doesn't work while the console is open.

- Use the mouse, or the keys that are written on the buttons. The same key or Esc closes the menu. The game goes on behind it, and you can [play while it's open](#playing-while-the-menu-is-open).
- Drag the bar at the side of a list to go through it quickly, or use the mouse wheel.
- Drag the top of the menu to move it, and it stays there. **Position** on the page **Menu** of the options puts it back next to the camera's picture.
- The upper buttons are for the open tab. The ones below the line are the same on every tab:
  - **Fly it** lets you fly the selected camera, **Next camera** selects the next one, and **Record video** [records what it sees](CAMERAS.md#recording-videos).
  - **Switch view** shows the camera on the whole screen, and your own view again after that.
  - **Pause**, **Back** and **Forward** are for the demo that plays.
  - **Hide HUD** hides [the HUD](#hiding-the-hud).
- **Options** has a list of pages on the left. The key O opens it from every tab, and goes back again.
- The page **Keys** in the options has the keys of all buttons.
- **Detach** takes the buttons [out of the menu](#detached-buttons).
- **Transparency** and **Buttons transparency** on the page **Menu** choose how much you see through the menu and through the detached buttons.
- To change a key, click its row and press the new key. If another button has that key, the two are swapped. A button that's on more than one tab has the same key everywhere. The first rows are for the keys that open the menu, and the last one brings back the normal keys.
- To remove a key, click its row and hold Esc for a moment. A short press on Esc keeps the key.
- **These keys work**, in the first row, chooses if the keys also work [while the menu is closed](#the-keys-in-the-game).

| Variable | Default | What it does |
| --- | --- | --- |
| `bxt_camera_menu_speed` | `1` | Speed of the mouse pointer in the menu. |
| `bxt_camera_game_keys` | `0` | `1` makes the keys of the menu also work while it's closed. |
| `bxt_camera_menu_keys` | | The buttons whose keys were changed in the menu, such as `add=A place=F3`. `NONE` is for a button without a key. |
| `bxt_camera_menu_transparency` | `10` | How much you see through the menu, in percent. |
| `bxt_camera_buttons_transparency` | `40` | The same for the detached buttons. |
| `bxt_camera_buttons_position` | | Where the detached buttons are, as a part of the screen, such as `0.5 1`. With nothing, they're in the menu. |
| `bxt_camera_menu_position` | | Where you moved the menu, as a part of the screen, such as `0.5 1`. Nothing puts it next to the camera's picture. |

### Playing while the menu is open

Normally the open menu has your mouse and all keys. To play while it's open, choose a key for **Hold for pointer** on the page **Keys** of the options.

- Until you hold that key, the game has your mouse and your keys, and your binds work as always. The keys on the buttons are darker then.
- While you hold it, the mouse moves the pointer. The keys on the buttons, the arrows, Enter, Esc and the mouse wheel are for the menu.
- Your keys for moving, jumping, ducking and walking slowly always move you. If a button has such a key, for example S for saving, it isn't shown. Click the button, or choose another key for it.
- The key that opens the menu also closes it without holding anything. While you type a name or choose a new key, all keys are for the menu.
- **Fly it** and **Turn with mouse** leave the menu open, and it stays open when you load a save.
- This is also for the detached buttons, and for the keys that [work while the menu is closed](#the-keys-in-the-game).

### Detached buttons

**Detach** in the lower right corner of the menu moves all buttons to their own place, which stays on the screen while the menu is closed. **Attach** puts them back.

- Drag them by the free space next to the tabs. They have their own tabs for cameras, paths and demos.
- To click them in the game, choose a key for **Hold for pointer** on the page **Keys**. While you hold that key, your mouse moves the pointer and doesn't turn you, and the keys on the buttons work.
- Without such a key, the keys on the buttons always work in the game, also if **These keys work** is only on for the menu. Keys for moving, shooting and other commands that start with `+` stay as they are then, so buttons with such a key don't show it.
- Buttons that need a list or a name open the menu, for example **New camera** and **Play**.
- **Hide HUD** also hides the buttons, and its key brings them back. They're never in the videos of the camera.
- **Plugin settings** in the Presets plugin also saves where they are.

### The keys in the game

With `bxt_camera_game_keys 1`, the keys of the menu also work while it's closed. For example, F flies the camera and T turns it with your mouse. A text at the bottom of the screen tells what a key did.

- If you chose a key for **Hold for pointer**, they only work while you hold it, and only your keys for moving stay as they are.
- Your binds aren't changed. While this is on, a key of the menu does what the button does, and your bind for that key works again when you turn it off.
- Keys for moving, shooting and other commands that start with `+` stay as they are. If a button has such a key, for example S for saving, choose another key for it.
- The keys for the points of a [path](CAMERAS.md#moving-along-a-path) work too, unless a button on the tab **Cameras** has the same key.
- While a demo plays, the keys for pausing and moving in it work too, and also the ones that you would move with, unless you fly a camera.
- With the Presets plugin you can switch between your normal keys and the ones for cameras. Save one preset with this on and one with it off, both with **Plugin settings**. They also have the keys that you changed. If a preset loads when the game starts, update it after changing keys.

## Hiding the HUD

**Hide HUD** in the menu, on all tabs, takes away the HUDs of the game and of Bunnymod XT with the crosshair, for example to watch a demo or to record your screen. What the camera plugin writes about a paused demo is also gone while the menu is closed.

| Command or variable | Default | What it does |
| --- | --- | --- |
| `bxt_camera_hud` | | Hides the HUD, or shows it again. This is for a key: `bind h "bxt_camera_hud"` |
| `bxt_camera_hide_hud` | `0` | `1` hides the HUD. |

- Your own values of `bxt_hud`, `bxt_disable_hud` and `crosshair` stay the same, so the HUD comes back like it was.
- The camera's picture has its own button, **Hide picture**, and your weapon has the game's `r_drawviewmodel 0`.
- What other plugins draw stays. The videos of the camera never have a HUD.

## Problems

| Problem | What to do |
| --- | --- |
| There's no picture | Check that `bxt_camera` is `1` and that you placed a camera on this map. If it's still missing, `bxt_camera_status` tells more. |
| The console says that something wasn't found or couldn't be hooked | This version of the game doesn't have what the camera needs for that feature. The other features still work. |
| "There's already a video with this name" | Videos are never replaced. Use another name, or delete the old one. |
| A recording stops, or the processor makes the video | See [the messages](ENCODER.md#messages). |

The page about demos has [its own list](DEMOS.md#problems).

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
- In its own folder, it only makes these files: `cameras.txt` when you save a camera, `kinds.txt` when you save a [kind of camera](CAMERAS.md#kinds-of-cameras), and the videos in `videos`. The game itself makes the demos that you record, in its folder `demos`, and the plugin makes that folder if it's missing.
- It starts no other program, except for `ffmpeg.exe` if you put it in the folder, and only when you record. [Its page](ENCODER.md) tells everything it does.
- It doesn't use the internet, and it sends nothing to anyone.
