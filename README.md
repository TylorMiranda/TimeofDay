# Time of Day

SKSE plugin for Skyrim SE, AE and VR. When the Sleep/Wait menu opens, Time of Day puts a full-screen dial over it:

- **Type the exact time** to wait or sleep until, to the minute. 12-hour (default) or 24-hour.
- **Or turn the dial** in 30-minute steps. The typed time and the dial grey each other out: whichever you used last is in charge.
- **Time / Date switch:** in Time mode one turn is 24 hours; in Date mode one turn is 24 days.
- **The sky in the dial follows the time you pick:** sunrise, midday, golden glow, sunset, then black with stars. The sun crosses the top half from left to right between sunrise and sunset; Masser and Secunda cross it through the night, hidden below the horizon.
- **Shows the resulting date and time**, and how long will pass.
- **Separate Wait and Sleep buttons.** Sleep only works from a bed, tent or bedroll.
- Text uses the font of whatever UI mods are installed.

The game's own Sleep/Wait menu still does the waiting, so sleep effects, rested bonuses and mods that react to waiting keep working.

Keys: digits type a time, A / P pick AM or PM, Backspace deletes, Left / Right or the mouse wheel turn the dial, Tab switches Time / Date, Enter waits (sleeps in a bed), Esc cancels.

Artwork for the dial goes in `Interface/TimeOfDay/art` (see the README there).

Settings: `SKSE/Plugins/TimeOfDay.json` remembers 12 / 24 hour.

## Building

xmake with CommonLibSSE-NG (submodule in `lib/commonlibsse-ng`), MSVC. `xmake config -m releasedbg && xmake build TimeOfDay`. Pushes to main build and publish TimeOfDay.zip to the `latest` release.

`tools/make_shell.py` writes the two small base Flash files in `data/Interface`. Core time math is tested natively by `tests/test_core.cpp`.

GPL-3.0.
