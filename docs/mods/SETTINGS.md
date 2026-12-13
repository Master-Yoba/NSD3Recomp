# How mods and their settings work

[Mods](../MODS.md) > How mods and their settings work

A deliberate change to the game is made here, never in the decomp, which has to stay
identical to the original. A mod is a patched copy of one decomp source file compiled in
place of the original (`patches/`, `cmake/DecompSources.cmake`, `tools/patch_source.py`). Every build
has every mod's patch; each patched line asks the mod's setting whether to act
(`src/compat/d3_mod_settings.h`), so mods are switched in the game, not by rebuilding.
All are off by default. Fixes for bugs in the original game (issue #235's follower pane, say)
are patched the same way, and are always on. How patches are written, tagged and checked:
docs/PATCHES.md.

A setting the game only reads as it starts (render size, the season, LAN play, the sharper
textures and shadows, among others) says so in its description, and its name has a ` *`
while a change waits. Each page ends with **Restart now**: pressed twice, it saves and starts
the game again, so those changes take effect. Under NSD3Recomp.exe on Windows the launcher
starts it again; on Mac and Linux the program replaces itself.

**Safe start.** A setting chosen for the next start can't keep you out of the menus that
change it. A start that never gets to the title screen (it crashes, hangs and is closed, or
is killed) has its untested changes undone at the next start: the game goes back to the
settings it last started with (kept as `<save>/mods-lastgood.txt`), or the build's when it
never started, and keeps the ones it tried as `<save>/mods-failed.txt`. The Mods pages' entries in
Options say when this has happened. Closing the game normally doesn't count as a failed start.

**The overlay menu.** On Windows, Linux and macOS, `F10` or a controller's two middle buttons
pressed together (Back + Start) open a menu of our own over the game, with every setting of the
Options Mods pages and pages you write yourself in a small text file. See
[OVERLAY.md](../OVERLAY.md).


Most settings take effect at once.
Deckard Cain's gems and the cube corruption make items that only load with the mod on, so
turning either off asks for a second press within five seconds.

The choices are saved in `<save>/mods.txt`, one `name = value` line each (an INI file that
RecompLauncher also edits; older `name value` lines are read too), and kept for later
starts; a setting not in the file takes the build's value. The `-DD3_MOD_*` options below
are those build values: what a new save starts with, so a build can ship with mods already
on. The game reads `mods.txt` again within a second of it changing, so it can also be
edited by hand while the game runs.

A setting can also be given for one run on the command line, over `mods.txt`'s value and
never saved: `--set name=value`, as many times as needed, for example
`NSD3Recomp.exe --set fps_cap=120 --set render_size=2560x1440` (or `./NSD3Recomp.sh ...` on
Linux and macOS). In a Steam shortcut, put them in the launch options. The names are
`mods.txt`'s. Choosing the same setting in the game's menus replaces the command line's value
(and saves it, as usual).

**The Mods page is deprecated.** [`Diablo III.command`](../BUILDING.md#the-easy-way) builds and starts the
game now. `Mods.command` (`python3 tools/mods.py`) still works, and its PS4 pack and 1.0
arena tools are still there, but its mod switches only
set the build values above, and its Armory tab is gone: the game has its own armory beside
the stash. Choose mods in the game.
