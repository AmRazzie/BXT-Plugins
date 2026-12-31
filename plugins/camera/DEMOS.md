# Demos

This page is about playing and recording demos with the [camera plugin](README.md). You don't need a camera for this. If you placed [some](CAMERAS.md), they work while a demo plays, and you can place, control and record them. A camera can also [belong to a demo or a folder](CAMERAS.md#saves), and then appears when you play it.

- [The tab for demos](#the-tab-for-demos)
- [Commands](#commands)
- [Settings](#settings)
- [Playing demos](#playing-demos)
- [Slower and faster](#slower-and-faster)
- [Playing a whole folder](#playing-a-whole-folder)
- [Renaming and deleting demos](#renaming-and-deleting-demos)
- [Recording demos](#recording-demos)
- [The whole level in a demo](#the-whole-level-in-a-demo)
- [Problems](#problems)

Some keys that are useful:

```
bind F9 "bxt_camera_demo_menu"
bind p "bxt_camera_demo_pause"
bind RIGHTARROW "bxt_camera_demo_forward"
bind LEFTARROW "bxt_camera_demo_back 10"
```

## The tab for demos

`bxt_camera_demo_menu` opens [the menu](MENU.md) with the tab **Demos**.

- The list has the demos in the folder that the game runs from, such as `valve` or `valve_WON`, and in the folders inside it. For each demo it has the first map, the length, and when it was recorded.
- Click a folder to open or close it, or use the left and right arrow keys. Page Up and Page Down go through a long list faster, and [the search](MENU.md#search) finds a demo by its name.
- Click a heading above the list to sort by it, and again for the other way around. **Sort demos** in the options does the same. Folders always come first.
- Click a demo two times to play it. The first click only asks, because playing a demo ends the game that you play. The menu stays open while the demo loads.
- Right click a demo to play it, to play the folder from there on, or to [rename or delete it](#renaming-and-deleting-demos).

The buttons below the list have symbols. Hold the pointer over one, and a box tells its name and its key. From left to right:

| Button | What it does |
| --- | --- |
| **Previous** | Goes to the demo before in the folder that plays. |
| **Back** | Goes back by some seconds, which you can choose in the options. |
| **Pause** | Pauses the demo, or continues it. At the end, it plays the demo again. |
| **Forward** | Goes forward by the same seconds. |
| **Next** | Goes to the next demo of the folder that plays. |
| **Slower**, the speed, and **Faster** | Change [the speed](#slower-and-faster). |
| **Play folder** | Plays [all demos of the selected folder](#playing-a-whole-folder). If a demo is selected, it's **Play from here**, which plays that one and the ones after it. |
| **Game folder** | Opens the folder of the game in Windows, so that you can add demos. New ones are in the list when you come back to the game. |
| **Record demo** | Starts recording [a demo](#recording-demos), and stops it. |

The timeline is for the demo that plays. Click it or drag its handle to go to another place, and the demo moves there when you let go. The white lines are where new levels start, and next to the pointer you see the time and the map.

**Demo menu** in the lower right corner pins a small menu with the same list, timeline and buttons to your screen, so you can use it [without the whole menu](MENU.md#pinned-menus).

## Commands

| Command | What it does |
| --- | --- |
| `bxt_camera_demo_menu` | Opens and closes the menu with the tab for demos. |
| `bxt_camera_demo_pause` | Pauses a demo while it plays, or continues it. |
| `bxt_camera_demo_forward [seconds]` | Goes forward in a demo. Without a number, by `bxt_camera_demo_seconds`. |
| `bxt_camera_demo_back [seconds]` | Goes back in a demo. Without a number, by `bxt_camera_demo_seconds`. |
| `bxt_camera_demo_goto <time>` | Goes to a time in the demo, in seconds or such as `1:30`. |
| `bxt_camera_demo_slower`, `bxt_camera_demo_faster` | Plays demos [slower or faster](#slower-and-faster) by one step. |
| `bxt_camera_demo_play_folder [folder]` | Plays [all demos of a folder](#playing-a-whole-folder), such as `runs/easy`, or `/` for all that you have. Without a name, it stops after the demo that plays now. |
| `bxt_camera_demo_next` | Goes to the next demo of the folder that plays. |
| `bxt_camera_demo_previous` | Goes to the demo before. |
| `bxt_camera_demo_record [name]` | Records a demo to [the folder `demos`](#recording-demos). Use it again to stop. |

## Settings

| Variable | Default | What it does |
| --- | --- | --- |
| `bxt_camera_demo_seconds` | `5` | How many seconds the buttons and the commands without a number go back and forward. |
| `bxt_camera_demo_speed` | `1` | How fast demos play, from `0.1` to `8`. `0.5` is half as fast, and `2` is twice as fast. |
| `bxt_camera_demo_sort` | `date` | The order of the list: `name`, `map`, `length` or `date`. With a `-` in front, such as `-name`, it's the other way around. |
| `bxt_camera_demo_reset_sounds` | `1` | `1` stops all sounds when a demo loads a level, so that the ones from the level before don't go on. `0` leaves them like in the game. It's **Restart sounds on new level** in the options. |
| `bxt_camera_demo_everything` | `0` | `1` puts everything in the level into the demos you record, not only what is near you. It's **Demo recording range** in the options. |

## Playing demos

- The camera can still move while the demo is paused. After you close the console or the menu, press any key, such as a movement key, before the mouse turns the camera.
- To go back, the demo starts again and quickly goes to the right place, so it loads the level again and takes longer in long demos. Start the demo with `playdemo <name>` or in the menu for this.
- While the menu is open or the small demo menu is pinned, the demo stops a moment before its end, because the game would go to its main menu, where the plugin's menu can't be shown. So you can go to another place, or choose the next demo. The button for pausing starts it from the beginning. Without these menus, the demo ends like always.
- The end of the timeline is a moment before the end of the demo, so that the demo doesn't end there.
- If you paused the game while you recorded, nothing changes in that part of the demo, and the timeline goes to its start.
- A video that you record waits while the demo is paused or moves to another place.
- Your keys work while a demo plays, instead of opening the menu.

## Slower and faster

**Slower** and **Faster** in the menu go to the next speed of 0.1, 0.25, 0.5, 0.75, 1, 1.5, 2, 4 and 8. A click on the number between them brings back the normal speed, and a right click on one of the three shows a list of all speeds. `bxt_camera_demo_speed` can also have a speed in between.

- The speed stays for the next demos, until you change it.
- Sounds keep their normal speed.
- A [video](CAMERAS.md#recording-videos) that you record has the speed that you see, so this also makes slow motion.
- Cameras on [a path](CAMERAS.md#moving-along-a-path) move with the demo.

## Playing a whole folder

Select a folder in the menu and click **Play folder** two times, or use `bxt_camera_demo_play_folder`. The demos play one after the other, in the same order as in the list, so sort the list first.

- Folders inside the folder are played too, and they come first, like in the list. The order doesn't change anymore while the folder plays.
- Each demo stops a moment before its end and the next one loads, so you don't see the game's main menu in between. After the last one, it's the same as with a single demo.
- In the list, the folder shows which demo plays, such as `2 of 12`.
- A demo that can't be played is skipped.
- It's over if you leave the demo, start another one, or click **Stop folder** two times. With that button, the demo that plays now goes on.

## Renaming and deleting demos

Right click a demo in the menu and choose **Rename** or **Delete**. Deleting needs a second click, and moves the demo to the recycle bin of Windows, where you can get it back.

- The [saves](CAMERAS.md#saves) for the demo stay with it when you rename it here.
- A demo that plays now, or one in a folder that plays, can't be renamed or deleted.

## Recording demos

`bxt_camera_demo_record`, or **Record demo** in the menu, records to the folder `demos` in the folder that the game runs from, such as `valve/demos`. The plugin makes that folder if it's missing. Without a name, the demo gets the name of the map and the time. The plugin uses `bxt_autorecord` of Bunnymod XT for that, so loading a save doesn't end the recording. The first demo is `run_1`, and after every load it goes on in the next one: `run_2`, `run_3` and so on. Older versions of the game also start a new one at a level change. To stop, press **Record demo** or run `bxt_camera_demo_record` again. The game's `stop` also ends it.

The game's own `record` command still works, stops at a loaded save like always, and saves where it always did, and the plugin only renames or deletes a demo if you [choose that](#renaming-and-deleting-demos).

## The whole level in a demo

A demo only has what the game sent to you while you recorded it, and nothing can add the rest later. Choose **The whole level** for **Recorded demos have** in the options, or run `bxt_camera_demo_everything 1`, before you record a demo, and it has the monsters, objects, effects and sounds of the whole level. When you play the demo, you can place the camera anywhere. You don't need a camera while you record.

- `bxt_camera_demo_everything` only does something while a demo is recorded. Your own view doesn't change, but the demos are bigger.
- The game can only send 256 entities at once. What's near you comes first, then what's near the camera, and then the rest. In levels with more, some far ones are missing.
- At the start of the demo and after loading, it takes a moment until all of them are there.
- You only hear the far sounds in the videos you record from the demo, not while you play it.
- Without it, a demo has what's near you, and near the camera if it was placed.

## Problems

| Problem | What to do |
| --- | --- |
| Far monsters are missing in a demo | It was recorded without `bxt_camera_demo_everything 1`. |
| The mouse doesn't turn the camera in a demo | Press a movement key after you close the console or the menu. |
| Sounds of the level before go on in the next one | Set `bxt_camera_demo_reset_sounds` to `1`. |
| The timeline stays empty | The plugin needs the file of the demo, so start it in the menu or with `playdemo <name>`. |
| A demo is not in the list | The list has the files that end with `.dem` in the folder of the running game. It looks again when you open the menu or come back to the game's window. |
