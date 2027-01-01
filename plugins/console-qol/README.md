# Console QoL

Makes the console easier to read and to search:

- [Overflow messages in demos](#overflow-messages-in-demos)
- [Hiding lines](#hiding-lines)
- [Repeated lines](#repeated-lines)
- [Highlighting lines](#highlighting-lines)
- [Searching](#searching)
- [Finding commands and variables](#finding-commands-and-variables)
- [Saving the console to a file](#saving-the-console-to-a-file)
- [Commands you typed](#commands-you-typed)

Copy this folder to `bxt_plugins` next to `BunnymodXT-Plugin.dll`, run `bxt_plugins_enable 1` and then `bxt_plugins_load console-qol`. It works with `sv_cheats 0`, needs a Bunnymod XT library with plugin API 3, and is only for Windows. It's made for versions 3248, 4554 and 6153 of the game.

Where a command takes a text:

- Write it in quotes. Without them the game splits it into pieces.
- It can be anywhere in the line. Upper and lower case are the same.
- `*` is any text: `"Unknown command: bxt_*"` is for unknown commands that start with `bxt_`.

## Overflow messages in demos

Bunnymod XT saves its own data in the demos you record, as comments in the console's language. When a demo starts, the game puts hundreds of them into its command queue at once, and prints "Cbuf_AddText: overflow" for each one that doesn't fit.

While the plugin is loaded, these comments stay out of the queue. There's nothing to turn on. Bunnymod XT still gets its data, because it reads it before that, and the demo file isn't changed. Overflow messages with another cause are still shown.

## Hiding lines

Nothing is hidden until you add a filter. For example, this hides the lines about commands that don't exist:

```
bxt_console_filter_add "Unknown command"
```

| Name | What it does |
| --- | --- |
| `bxt_console_filter_add "text"` | Hides every line that has the text. |
| `bxt_console_filter_list` | Shows the filters, and how many lines each has hidden since the plugin was loaded. |
| `bxt_console_filter_remove <number or "text">` | Removes one filter. The number is the one in the list. |
| `bxt_console_filter_clear` | Removes all filters. |
| `bxt_console_only "text"` | Shows only the lines that have the text. Without a text it shows everything again. It's forgotten when the game closes. |
| `bxt_console_filter` | `1` (default) hides lines. `0` shows everything without removing the filters, also with `bxt_console_only`. |

The filters are remembered in `filters.txt` in the plugin's folder, with one filter on each line. You can edit it or give it to others. Run `bxt_plugins_reload console-qol` after changing it.

## Repeated lines

If the same line is printed many times in a row, it's shown once, with the number of times below it:

```
Can't find that sound
(x339)
```

The number appears when another line comes, or after half a second. If the line comes again after a longer pause, it's shown again. Turn this off with `bxt_console_combine 0`.

## Highlighting lines

| Name | What it does |
| --- | --- |
| `bxt_console_highlight_add "text"` | Highlights every line that has the text. |
| `bxt_console_highlight_list` | Shows the texts. |
| `bxt_console_highlight_remove <number or "text">` | Removes one. |
| `bxt_console_highlight_clear` | Removes all of them. |

The line gets the color that the console uses for the messages of `developer 1`. The console only has these two colors. In versions with the older console, and for the messages of `developer 1`, the line starts with `>>` instead. The texts are remembered in `highlights.txt`.

## Searching

`bxt_console_find "text"` shows the last 50 lines that have the text, with the time of each. It searches the last 10000 lines since the plugin was loaded, also the hidden ones.

## Finding commands and variables

`bxt_console_commands "text"` shows the commands and variables that have the text in their name, and the values of the variables. It finds those of the game, Bunnymod XT and the plugins.

## Saving the console to a file

| Name | What it does |
| --- | --- |
| `bxt_console_save` | Writes the last 10000 lines to a new file. |
| `bxt_console_log` | `1` writes every new line to a file, with one file for each day. `0` (default) doesn't. It's remembered after restarting the game. |

The files are in the `logs` folder in the plugin's folder, and each line has its time. They also have the hidden lines.

## Commands you typed

The commands you type in the console are remembered after restarting the game. The arrow keys still only have those from this time.

| Name | What it does |
| --- | --- |
| `bxt_console_history` | Shows the last 50 commands with their numbers. With a `"text"` it shows only those that have it. |
| `bxt_console_history_run <number>` | Runs one of them again. |

The last 500 different commands are in `history.txt` in the plugin's folder. Commands with `password` or `rcon` in them are never written there. In the newer console a command is only remembered if you press Enter, and not if you click *Submit*.

## Test: the plugin's own console

This is the first test of a console that the plugin draws itself. For now it only works in the main menu, and it's off until you run `bxt_console_window 1`.

Then the key left of `1` opens and closes it instead of the game's console. **Hold Shift with that key to get the game's own console**, which always works. In a map the key opens the game's console as before.

It starts with the lines that the game printed before the plugin was loaded. The plugin gets them by running the game's `condump` command once, reads the file that it writes, and deletes that file. Those lines have no time.

| Key | What it does |
| --- | --- |
| Enter | Runs the command. |
| Up and Down | Go through the commands you typed, also those from before restarting the game. |
| Page Up, Page Down and the mouse wheel | Move through the lines. |
| Ctrl+V | Pastes text. |
| Esc or the *x* | Closes it. |

| Name | What it does |
| --- | --- |
| `bxt_console_window` | `1` uses the plugin's own console in the main menu. `0` (default) doesn't. |
| `bxt_console_window_toggle` | Opens or closes it. |
| `bxt_console_window_status` | Shows what works and what doesn't, for reporting problems. |

It needs the game's OpenGL mode.

## Good to know

- `qconsole.log`, which the game writes with `-condebug`, still has every line. Only with the older console the hidden and combined lines are left out of it too.
- Only new lines are changed. The ones that are already in the console stay there.
- The commands you type are always shown in the newer console, because it writes them itself.
- The plugin's own messages are never hidden, and searching and saving leave them out.
- Text that the game prints without ending the line can appear a moment later.
- Keep `filters.txt`, `highlights.txt`, `history.txt` and `logs` when you update the plugin.
