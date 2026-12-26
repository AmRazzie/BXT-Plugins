# Raw input

Turns your view with the mouse's own movement, without the acceleration and pointer speed of Windows, like RInput does. Unlike with RInput, the cursor keeps working in menus.

Copy this folder to `bxt_plugins` next to `BunnymodXT-Plugin.dll` and run `bxt_plugins_enable 1`. It works with `sv_cheats 0`, needs a Bunnymod XT library with plugin API 3, and is only for Windows.

**Don't use it together with RInput.** If RInput is running, the plugin says so in the console and does nothing. If your runs are for a leaderboard, ask the moderators first whether it's accepted in place of RInput.

| Name | What it does |
| --- | --- |
| `bxt_rawinput` | `1` (default) turns raw input on, and `0` off. |
| `bxt_rawinput_status` | Shows whether raw input is on, and if not, why. |

`sensitivity` works like before, and should feel the same as with RInput.

## Newer versions of the game

Some versions have their own raw input, `m_rawinput`. While that's `1`, the plugin does nothing. With `m_rawinput 0` the plugin is used instead.

## How it works

The game's client library turns the view by looking at how far the Windows cursor has moved from the center of the window. RInput replaces the cursor's position with its own count of the mouse's movement for the whole game, so menus also get a position where the cursor isn't. This plugin only gives that count to the client library, and everything else gets the real cursor.

## If it doesn't work

Move the mouse around in a map, run `bxt_rawinput_status`, and include what it prints when you report the problem:

- "Mouse events" should grow when you move the mouse.
- "Cursor reads by the client" should grow while you play. If it stays at 0, something else is between the game and Windows, such as an overlay, or the client library is encrypted.
