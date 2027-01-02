# Camera

Place cameras anywhere in the level and see what happens there in a corner of your screen while you play, record videos, and play demos and move in them. The plugin has two parts, and you can use one without the other:

| Part | What it's for |
| --- | --- |
| [Cameras](CAMERAS.md) | Placing cameras, flying them around, switching between them, letting them follow you or a monster, saving them, and recording videos. |
| [Demos](DEMOS.md) | Finding and playing demos, pausing them, moving in them, playing them slower or faster, and recording demos that have the whole level. |

Each part has its own page with its commands and settings. There are three more pages:

- [The menu](MENU.md) is about using the menu, its keys and options, and pinning parts of it to your screen.
- [Making videos](ENCODER.md) is about ffmpeg, which makes the videos, and how to choose the way they are made.
- [How the camera works](TECHNICAL.md) explains the inside of the plugin, for developers.

This page is about everything else:

- [Installing](#installing)
- [Getting started](#getting-started)
- [The menu](#the-menu)
- [Hiding the HUD](#hiding-the-hud)
- [Problems](#problems)
- [Counting what is used](#counting-what-is-used)
- [Limits](#limits)
- [What the plugin does on your computer](#what-the-plugin-does-on-your-computer)

## Installing

1. Copy the whole `camera` folder to `bxt_plugins`, next to `BunnymodXT-Plugin.dll`.
2. Run `bxt_plugins_enable 1` in the console, and then `bxt_plugins_load camera`. You only need to do this once.

The plugin is made for versions 3248, 4554 and 6153 of the game, and works with `sv_cheats 0`. It needs a library with plugin API 12, which draws the menus and the bar for switching between them.

| File | What it is |
| --- | --- |
| `plugin.dll` | The camera. |
| `plugin.json` | The name and version of the plugin. |
| `README.md`, `CAMERAS.md`, `DEMOS.md`, `MENU.md`, `ENCODER.md`, `TECHNICAL.md` | These pages. |

To update, run `bxt_plugins_reload camera`, copy the new files over the old ones, and type `y` in the console. Keep the folder `saves`, `cameras.txt`, `kinds.txt`, `menus.txt`, `videos` and `ffmpeg.exe`, which are yours. You can delete `video-encoder.exe`, which old versions used. If you have the very old camera with a `main.lua`, delete that file, because a plugin can't have both.

## Getting started

1. Stand where the camera should be, look where it should look, and run `bxt_camera_place`.
2. Walk away. The camera's view stays in the corner.
3. Run `bxt_camera_record` to start a video, and again to stop.

To look around before you place one, run `bxt_camera_freecam` and fly to the right place first.

Buttons for all of this are in the top right corner of your screen. Hold Alt to get the mouse, and click them. If you don't want them there, click their pins: then they only show next to the menu.

Give the menu a key for everything else:

```
bind F8 "bxt_camera_menu"
```

`bxt_camera_help` lists the most important commands in the console.

## The menu

The menu has everything of the plugin in the tabs **Cameras**, **Path**, **Demos**, **Saves** and **Options**, and a search to find it. You can also pin parts of it to your screen, build your own menus, and choose all keys. [Its page](MENU.md) explains how it works.

## Hiding the HUD

**Hide HUD** in the menu, on all tabs, takes away the HUDs of the game and of Bunnymod XT with the crosshair, everything that you [pinned](MENU.md#pinned-menus), and the [cameras in the level](CAMERAS.md#seeing-the-cameras-in-the-level), for example to watch a demo or to record your screen. What the camera plugin writes about a paused demo is also gone while the menu is closed.

To see everything for a moment, hold Alt, or your own [**Keybind to use the mouse**](MENU.md#playing-while-the-menu-is-open). When you let go, it's hidden again. This needs a pinned or open menu.

| Command or variable | Default | What it does |
| --- | --- | --- |
| `bxt_camera_hud` | | Hides the HUD, or shows it again. This is for a key: `bind h "bxt_camera_hud"` |
| `bxt_camera_hide_hud` | `0` | `1` hides the HUD. |

- Your own values of `bxt_hud`, `bxt_disable_hud` and `crosshair` stay the same, so the HUD comes back like it was.
- The camera's picture has its own button, **Hide picture**, and your weapon has the game's `r_drawviewmodel 0`.
- What other plugins draw stays.
- To hide everything of the camera plugin instead, use `bxt_plugins_hud camera`, which needs plugin API 9. The camera's view stays if it's on the whole screen. `bxt_plugins_keys` turns off its keys, together with the keybinds of all other plugins. The menu can't be opened during either of them, and with the keybinds off you can't fly a camera.
- For videos you don't need this. The camera's view never has a HUD, and [an option](CAMERAS.md#what-videos-have) leaves it out of the main view.

## Problems

| Problem | What to do |
| --- | --- |
| There's no picture | Check that `bxt_camera` is `1` and that you placed a camera on this map. If it's still missing, `bxt_camera_status` tells more. |
| The console says that something wasn't found or couldn't be hooked | This version of the game doesn't have what the camera needs for that feature. The other features still work. |
| "There's already a file with this name" | Videos and sounds are never replaced. Use another name, or delete the old one. |
| A button of a pinned menu does nothing | `bxt_camera_status` shows at its end what got the last click. Send that line when you report the problem. |
| A recording stops, or the processor makes the video | See [the messages](ENCODER.md#messages). |

The page about demos has [its own list](DEMOS.md#problems).

## Counting what is used

This is for testing the plugin, and will be removed later. It's off by default.

| Command or variable | Default | What it does |
| --- | --- | --- |
| `bxt_camera_usage` | `0` | `1` counts which buttons, commands and settings are used, and how: with the menu, a pinned menu, a key or the console. It also notes the last 300 changes of settings with the time and what made them. |
| `bxt_camera_usage_report` | | Writes `usage.txt` in the plugin's folder, with what is used the most, and what was never used. |
| `bxt_camera_usage_reset` | | Starts again at 0. |

The counts stay in `usage-data.txt` between starts of the game. A new version of the plugin goes on with them.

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
- In its own folder, it only makes these files: the folder `saves` with your [cameras](CAMERAS.md#saves), and copies of the demos that you save cameras for if they are in a folder with others, `kinds.txt` when you save a [camera preset](CAMERAS.md#camera-presets), `menus.txt` when you save a [preset](MENU.md#presets) of pinned menus, the videos and sounds in `videos`, and `usage.txt` and `usage-data.txt` if you turn on [counting](#counting-what-is-used). The game itself makes the demos that you record, in its folder `demos`, and the plugin makes that folder if it's missing.
- It only renames or deletes a demo or a save when you choose that in the menu. Deleted ones go to the recycle bin of Windows.
- The buttons **Game folder** and **Open folder** open the folders of the game and of your saves in Windows.
- It starts no other program, except for `ffmpeg.exe` if you put it in the folder, and only when you record. [Its page](ENCODER.md) tells everything it does.
- It doesn't use the internet, and it sends nothing to anyone.
