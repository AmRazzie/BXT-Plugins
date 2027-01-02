# The menu

This page is about the menu of the [camera plugin](README.md). What you can do with it is on the pages for [cameras](CAMERAS.md) and [demos](DEMOS.md).

- [Opening it](#opening-it)
- [Using it](#using-it)
- [Search](#search)
- [The options](#the-options)
- [Keys](#keys)
- [Typing](#typing)
- [Playing while the menu is open](#playing-while-the-menu-is-open)
- [The keys in the game](#the-keys-in-the-game)
- [Pinned menus](#pinned-menus)
- [Your own menus](#your-own-menus)
- [Presets](#presets)
- [Variables](#variables)

## Opening it

| Command | What it does |
| --- | --- |
| `bxt_camera_menu` | Opens and closes the menu on the tab for [cameras](CAMERAS.md#the-tab-for-cameras). |
| `bxt_camera_path_menu` | The same for the tab for [paths](CAMERAS.md#the-tab-for-paths). |
| `bxt_camera_demo_menu` | The same for the tab for [demos](DEMOS.md#the-tab-for-demos). |
| `bxt_camera_saves_menu` | The same for the tab for [saves](CAMERAS.md#saves). |
| `bxt_camera_options_menu` | The same for [the options](#the-options). |
| `bxt_camera_last_menu` | Opens the menu the way it was the last time, and closes it from every tab. |
| `bxt_camera_help` | Lists the most important commands in the console, and the keys that you gave them. |

If another tab is open, the first five change the tab. They need a key, because the menu doesn't work while the console is open. You can choose the keys in the menu, or with `bind`:

```
bind F8 "bxt_camera_menu"
```

The same key or Esc closes the menu. The game goes on behind it, and you can [play while it's open](#playing-while-the-menu-is-open).

The menu and the pinned menus look like the **Plugins** menu of Bunnymod XT. Their size, text size, colors, transparency and pointer speed are the ones that you choose there, for all menus. Only one full menu is open at a time: opening this one closes the menu of another plugin. **Open menu** in the Plugins menu opens it too.

**Hold Alt to use the mouse and the keys of the menu.** The same goes for the buttons that are on your screen from the start, see [Pinned menus](#pinned-menus).

## Using it

- **Above the list and the settings** is the name of the camera or save that you chose, with **Actions**: a click lists everything that you can do with it.
- **+ New camera** below the list adds one, and **?** next to it starts the guide.
- A setting with **an arrow** opens a list of all its values.
- Click a tab or press Tab to change it.
- **Left click** a setting for its next value, and **right click** it for the one before. Drag the sliders, or use the arrow keys.
- The mouse wheel only scrolls lists. You can also drag the bar at their side.
- **Right click a camera or a demo** for a list of what you can do with it. A right click on the free place below the cameras is for all of them.
- **Hold the pointer over a button**, and a box tells what it does. For settings, the text is at the bottom of the menu, and every setting has one.
- A setting in gray is off, such as a camera that follows nothing.
- **Drag the top** of the menu to move it, and **the dots in its bottom right corner** to change its size. **Position** and **Size** in the options, under **Menu** and **Look**, bring back the normal ones.
- **Hold MOUSE3** and move the mouse to [turn the selected camera](CAMERAS.md#turning-it-in-the-menu).

**Controls**, next to the menu, has the buttons for every tab:

| Button | What it does |
| --- | --- |
| **Freecam** | Lets you [fly around](CAMERAS.md#freecam) with a temporary camera. |
| **Switch view** | Shows the camera on the whole screen, and your own view again after that. |
| **Camera grid** | Splits your screen between [several cameras](CAMERAS.md#several-cameras-at-once), and shows the game again after that. Click a view to select its camera. |
| **Previous camera** and **Next camera** | Selects another camera of the map. |
| **Record video** | [Records](CAMERAS.md#recording-videos) to a video. |
| **Hide picture** | Hides the camera's picture. |
| **Hide HUD** | Hides [the HUD](README.md#hiding-the-hud). |

## Typing

Names and searches follow your own keyboard layout, with Shift and AltGr, so you can type letters such as `ä` and symbols such as `@`. The characters that Windows or Linux don't allow in the names of files are left out of names.

## Search

Click the field next to the tabs or press I, and type a part of a name. It finds buttons, settings, options and keys, and shows where they are. It also finds the ones that the menu doesn't show with **Simple**. Enter or a click goes there, and Esc ends the search.

- On the tab **Demos** it also finds your demos, in their folders. Click a folder in the results to close or open it.
- You can also type a key, such as `F8`, to see what it does.

## The options

The tab **Options** has everything that isn't only for one camera. O opens it from every tab, and goes back again. Its parts are in a list on the left, and a click on an orange header opens or closes what is below it.

| Part | What's there |
| --- | --- |
| **Default settings** | What new cameras start with. The cameras that you already have stay as they are. |
| **Cameras** | **Picture** is for the camera's picture, **Recording** is for [what videos have](CAMERAS.md#what-videos-have), and **View and control** has the cameras in the level, the crosshair and flying. |
| **Path** | The line of a path. |
| **Demos** | The order of the list, the speed, and [what recorded demos have](DEMOS.md#the-whole-level-in-a-demo). |
| **Menu** | **Look** is for the size, place and transparency of the menu, and **Settings in the menu** there changes between **Simple** and **All**. **Simple** has the settings that most people need, on every tab and in the options. The button **All settings** or **Simple settings** below the list on the left does the same. The others are for [pinned menus](#pinned-menus), [your own menus](#your-own-menus) and [presets](#presets). |
| **Keybinds** | [The keybinds](#keys) of all buttons. |

## Keys

The keys are written on the buttons. To change them, go to **Keybinds** in the options:

- Click a row and press the new key. If another button has that key, the two are swapped. A button that's on more than one tab has the same key everywhere.
- To remove a key, click its row and hold Esc for a moment. A short press on Esc keeps the key.
- The part **General** has the keys that open the menu. Its last row brings back the normal keys of all buttons.

## Playing while the menu is open

The game goes on while the menu is open, and you can move like always. In the look that all plugin menus share, **the open menu always has your mouse**, as the other plugins' menus do. Clicks, the mouse wheel and Esc are for the menu, and your keys for moving still move you. The key below is then for pinned menus only. Without that look, to use the menu, hold Alt. You can choose another key for **Keybind to use the mouse** in the options, under **Keybinds** and **Every tab**. If you [remove the key](#keys), the open menu always has your mouse and all keys.

- Until you hold that key, the game has your mouse and your keys, and your binds work as always. The keys on the buttons are darker then.
- **While a demo plays, the keys on the buttons work without holding it**, because your keys for moving and shooting do nothing there. For example, Space pauses the demo. While you fly a camera, the keys for moving fly it. You still hold it for the pointer, the arrows, Enter and the mouse wheel.
- While you hold it, the mouse moves the pointer, and the keys on the buttons, the arrows, Enter, Esc and the mouse wheel are for the menu.
- **To keep the pointer without holding the key**, right click a free place while you hold it. It stays until you press the key again or Esc.
- Your keys for moving, jumping, ducking and walking slowly always move you. If a button has such a key, for example S for saving, it isn't shown. Click the button, or choose another key for it.
- The key that opens the menu also closes it without holding anything. While you type a name or choose a new key, all keys are for the menu.
- **Freecam**, **Control camera** and **Turn with mouse** leave the menu open, and it stays open when you load a save.
- This is also for pinned menus, and for the keys that [work while the menu is closed](#the-keys-in-the-game).

## The keys in the game

With **These keys work** in the options, or `bxt_camera_game_keys 1`, the keys of the menu also work while it's closed. For example, F starts the freecam and T turns the camera with your mouse. A text at the top of the screen tells what a key did.

- With a [**Keybind to use the mouse**](#playing-while-the-menu-is-open), which is Alt at first, they only work while you hold it, and only your keys for moving stay as they are. In demos you don't have to hold it.
- Your binds aren't changed. While this is on, a key of the menu does what the button does, and your bind for that key works again when you turn it off.
- Keys for moving, shooting and other commands that start with `+` stay as they are. If a button has such a key, for example S for saving, choose another key for it.
- The keys for the points of a [path](CAMERAS.md#moving-along-a-path) work too, unless a button on the tab **Cameras** has the same key.
- While a demo plays, the keys for pausing and moving in it work too, and also the ones that you would move with, unless you fly a camera.
- With the Presets plugin you can switch between your normal keys and the ones for cameras. Save one preset with this on and one with it off, both with **Plugin settings**. They also have the keys that you changed. If a preset loads when the game starts, update it after changing keys.

## Pinned menus

While the menu is open, **Controls**, **Buttons** and the **Demo menu** are next to it. Each has a pin. **Pinned** (the pin is orange), it stays on your screen after you close the menu. Not pinned, it closes with the menu. **Pinned menus** at the top of the menu lists them all, and a click pins or unpins one, also your own menus.

| Menu | What it has |
| --- | --- |
| **Controls** | The buttons that every tab has. |
| **Buttons** | The buttons of the tab for cameras or paths, with small tabs to change between them. |
| **Demo menu** | A small menu with the list of demos, the timeline and the buttons for playing. It's hidden while the menu shows the tab **Demos**, which has the same. |

**Controls** and **Buttons** are pinned from the start, in the top right corner. You can drag each one. Where you put one that isn't pinned only counts until you close the game.

Without the look that all plugin menus share, these buttons are at the bottom of the menu instead, and the pins in its lower right corner put them on your screen.

- To click them in the game, hold Alt, or the key that you chose for [**Keybind to use the mouse**](#playing-while-the-menu-is-open). While you hold it, your mouse moves the pointer and doesn't turn you, and the keys on the buttons work. While a demo plays, the keys also work without holding it.
- Without such a key, the keys on the buttons always work in the game, also if **These keys work** is only on for the menu. Keys for moving, shooting and other commands that start with `+` stay as they are then, so buttons with such a key don't show it.
- They only have the buttons that can do something now. For example, there's no **Next camera** with only one camera.
- Drag them by a free place to move them, and by the dots in their bottom right corner to change their size.
- With buttons pinned and a key for the pointer, the keys for the tabs **Cameras** and **Path** change the tab of the pinned buttons. If that tab is already there, or if you hold the pointer's key too, they open the whole menu.
- Buttons that need a list or a name open the menu, for example **New camera**.
- **Hide HUD** also hides everything that is pinned. Hold Alt to see and click it again for that moment. During a video, only the menus come back and not the HUD of the game. It's never in a video of the plugin.

The options have more for this, under **Menu** and **Pinned buttons**:

| Option | What it does |
| --- | --- |
| **Layout** | With **Groups that snap**, you can drag each one, and it snaps to the edges of the screen and to the other ones. Until you drag **Controls**, it stays next to **Buttons**. With **One block**, both are pinned together. Pinning **Controls** changes to this. |
| **Tab, in a row** and **Controls, in a row** | How many buttons are next to each other, for groups. |
| **Order of buttons** | Lets you drag the buttons into another order, in the menu and on the screen. **Done** or Esc ends it. |
| **Places of buttons** | Brings back the first order and places. |
| **Transparency** | How much more you see through what is pinned. |

## Your own menus

You can make menus with only the buttons that you want. They stay on your screen, also next to the other pinned ones.

1. In the options, open **Menu** and then **Your menus**, click **New menu**, and type a name.
2. Click **Add a button** and choose from the list, which stays open for the next one. A right click on the menu on your screen does the same.
3. Drag the menu to its place.

The same page is for renaming, hiding and deleting a menu, and for removing its buttons. The pin on the menu hides it.

## Presets

A preset has everything that is pinned, with its places, sizes and order, and your own menus. For example, you can have one for making videos and one for watching demos.

In the options, open **Menu** and then **Presets**. **Save as a preset** asks for a name, and a click on a preset loads it. A right click on one lets you replace or delete it. They are in `menus.txt` in the plugin's folder. If you use the Presets plugin, **Plugin settings** there also saves what is pinned.

## Variables

The menu changes most of these for you.

| Variable | Default | What it does |
| --- | --- | --- |
| `bxt_camera_open_keys` | | The keybinds that open the menu, if you chose them in the menu. |
| `bxt_camera_menu_simple` | `0` | `1` shows the settings that most people need, and `0` shows all of them. |
| `bxt_camera_menu_position` | | Where you moved the menu, as a part of the screen, such as `0.5 1`. Nothing puts it next to the camera's picture. |
| `bxt_camera_menu_sizes` | | The sizes of the menus that you changed, such as `menu=26.5x12 demos=11x7`. |
| `bxt_camera_menu_keys` | | The buttons whose keys were changed in the menu, such as `add=A place=F3`. `NONE` is for a button without a key. |
| `bxt_camera_game_keys` | `0` | `1` makes the keys of the menu also work while it's closed. |
| `bxt_camera_buttons_transparency` | `7` | How much you see through what is pinned, in percent. |
| `bxt_camera_buttons_layout` | `1` | `0` pins the buttons in one block, and `1` in groups that snap. |
| `bxt_camera_buttons_position` | `1 0` | Where the pinned buttons are, as a part of the screen. With nothing, they're in the menu. |
| `bxt_camera_controls_position` | `beside` | The same for the controls that every tab has. `beside` is next to the other buttons. |
| `bxt_camera_demos_position` | | The same for the small demo menu. |
| `bxt_camera_buttons_columns` | `1` | With groups, how many buttons of the tab are in a row. |
| `bxt_camera_controls_columns` | `1` | The same for the controls. |
| `bxt_camera_buttons_order` | | The order of the buttons, if you changed it. |
| `bxt_camera_own_menus` | | Your own menus. |
