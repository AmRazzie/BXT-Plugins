# Demos

This page is about playing and recording demos with the [camera plugin](README.md). You don't need a camera for this. If you placed [some](CAMERAS.md), they work while a demo plays, and you can place, control and record them.

- [The tab for demos](#the-tab-for-demos)
- [Commands](#commands)
- [Settings](#settings)
- [Playing demos](#playing-demos)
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

`bxt_camera_demo_menu` opens [the menu](README.md#the-menu) with the tab **Demos**.

- The list has the demos in the folder that the game runs from, such as `valve` or `valve_WON`, and in the folders inside it. For each demo it has the first map, the length, and when it was recorded.
- Click a folder to open or close it, or use the left and right arrow keys. Page Up and Page Down go through a long list faster.
- Click a heading above the list to sort by it, and again for the other way around. **Sort demos** in the options does the same. Folders always come first.
- Click a demo two times to play it. The first click only asks, because playing a demo ends the game that you play. The menu stays open while the demo loads.
- The timeline below the list is for the demo that plays. Click it or drag its handle to go to another place, and the demo moves there when you let go. The white lines are where new levels start, and next to the pointer you see the time and the map.
- **Pause**, **Back** and **Forward** are for the demo that plays. Their keys work on the tab for cameras too.
- **Record demo** starts recording [a demo](#recording-demos), and the same button stops it.
- **Whole level** turns `bxt_camera_demo_everything` [on and off](#the-whole-level-in-a-demo).

## Commands

| Command | What it does |
| --- | --- |
| `bxt_camera_demo_menu` | Opens and closes the menu with the tab for demos. |
| `bxt_camera_demo_pause` | Pauses a demo while it plays, or continues it. |
| `bxt_camera_demo_forward [seconds]` | Goes forward in a demo. Without a number, by `bxt_camera_demo_seconds`. |
| `bxt_camera_demo_back [seconds]` | Goes back in a demo. Without a number, by `bxt_camera_demo_seconds`. |
| `bxt_camera_demo_goto <time>` | Goes to a time in the demo, in seconds or such as `1:30`. |
| `bxt_camera_demo_record [name]` | Records a demo to [the folder `demos`](#recording-demos). Use it again to stop. |

## Settings

| Variable | Default | What it does |
| --- | --- | --- |
| `bxt_camera_demo_seconds` | `5` | How many seconds the buttons and the commands without a number go back and forward. |
| `bxt_camera_demo_sort` | `date` | The order of the list: `name`, `map`, `length` or `date`. With a `-` in front, such as `-name`, it's the other way around. |
| `bxt_camera_demo_everything` | `0` | `1` puts everything in the level into the demos you record, not only what is near you. |

## Playing demos

- The camera can still move while the demo is paused. After you close the console or the menu, press any key, such as a movement key, before the mouse turns the camera.
- To go back, the demo starts again and quickly goes to the right place, so it loads the level again and takes longer in long demos. Start the demo with `playdemo <name>` or in the menu for this.
- While the menu is open, the demo stops a moment before its end, because the game would go to its main menu, where the plugin's menu can't be shown. So you can go to another place, or choose the next demo. **Play again** starts it from the beginning. Without the menu, the demo ends like always.
- The end of the timeline is a moment before the end of the demo, so that the demo doesn't end there.
- If you paused the game while you recorded, nothing changes in that part of the demo, and the timeline goes to its start.
- A video that you record waits while the demo is paused or moves to another place.
- Your keys work while a demo plays, instead of opening the menu.

## Recording demos

`bxt_camera_demo_record`, or **Record demo** in the menu, records to the folder `demos` in the folder that the game runs from, such as `valve/demos`. The plugin makes that folder if it's missing. Without a name, the demo gets the name of the map and the time. The game's own `record` command still works and saves where it always did, and the plugin never moves or renames your demos.

## The whole level in a demo

A demo only has what the game sent to you while you recorded it, and nothing can add the rest later. Run `bxt_camera_demo_everything 1` before you record a demo, and it has the monsters, objects, effects and sounds of the whole level. When you play the demo, you can place the camera anywhere. You don't need a camera while you record.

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
| The timeline stays empty | The plugin needs the file of the demo, so start it in the menu or with `playdemo <name>`. |
| A demo is not in the list | The list has the files that end with `.dem` in the folder of the running game. Close the menu for a moment, and it looks again. |
