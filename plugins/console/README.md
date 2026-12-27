# Console

Hides the lines you don't want to see in the console.

Copy this folder to `bxt_plugins` next to `BunnymodXT-Plugin.dll` and run `bxt_plugins_enable 1`. It works with `sv_cheats 0`, needs a Bunnymod XT library with plugin API 3, and is only for Windows. It's made for versions 3248, 4554 and 6153 of the game.

## Hiding lines

Nothing is hidden until you add a filter. For example, this hides the "Cbuf_AddText: overflow" lines when a demo starts:

```
bxt_console_filter_add "Cbuf_AddText: overflow"
```

| Name | What it does |
| --- | --- |
| `bxt_console_filter_add "text"` | Hides every line that has the text somewhere in it. |
| `bxt_console_filter_list` | Shows the filters, and how many lines each has hidden since the plugin was loaded. |
| `bxt_console_filter_remove <number or "text">` | Removes one filter. The number is the one in the list. |
| `bxt_console_filter_clear` | Removes all filters. |
| `bxt_console_filter` | `1` (default) hides the lines, and `0` shows everything without removing the filters. |

- Write the text in quotes. Without them the game splits it into pieces.
- Upper and lower case are the same.
- `*` is any text: `"Unknown command: bxt_*"` hides the lines about unknown commands that start with `bxt_`.

The filters are remembered in `filters.txt` in the plugin's folder, with one filter on each line. You can edit it or give it to others. Run `bxt_plugin_load console` after changing it. Keep the file when you update the plugin.

## Good to know

- Hidden lines are also left out of `qconsole.log`, which the game writes with `-condebug`, and of the text at the top of the screen. Run `bxt_console_filter 0` before you make a log for reporting a problem.
- Only new lines are hidden. The ones that are already in the console stay there.
- The commands you type are always shown in the newer console, because it writes them itself.
- The plugin's own messages are never hidden.
- While there are filters, text that the game prints without ending the line can appear a moment later.
