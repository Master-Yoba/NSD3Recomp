# Switch cheat codes

[Mods](../MODS.md) > Switch cheat codes

If you used cheats on the Switch, you can give the game the same cheat file. Nothing is
compiled, and nothing in the file is run: a Switch code changes the Switch's own machine code,
which this build doesn't have. Instead the game knows codes by the address and value they
write, and a known code turns on the mod in this build that does the same thing.

**Codes known so far** (each cheat's own lines, as they are written for the Switch version
named):

| Cheat | Version | First line | Turns on |
|---|---|---|---|
| Unlimited MP (any resource) | 2.7.7 | `04000000 0047ACFC D503201F` | **Unlimited resource** |
| No cooldown (Jester God) | 2.7.6 | `04000000 007396D0 1E2703E0` | **No cooldown** |
| No paragon reset (stat cap bypass) (Jester God) | 2.7.6 | `04000000 007F7230 1400001F` | **No paragon reset** |
| Pickup Radius +10 billion (Jester God) | 2.7.6 | `04000000 00C72E28 12817962` | **Huge pickup radius** |

A cheat is on only when every one of its lines is known, so copy the whole cheat.

**How to use them**

1. Find your save folder, the one that holds `mods.txt`: `recompdata/saves` inside the
   NSD3Recomp folder (`recompdata\saves` on Windows). RecompLauncher keeps it in its own
   data folder for the game instead.
2. In it, make a folder called `cheats` if there isn't one.
3. Copy your Switch cheat file into `cheats` and name it `codes.txt`. Or make a folder
   `cheats/codes` and put any number of `.txt` cheat files in it under any names, for example
   the Switch's own `<build id>.txt` from `atmosphere/contents/<title id>/cheats/`.
   You can also paste codes into a new text file yourself, like this:
   ```
   [Unlimited MP]
   04000000 0047ACFC D503201F
   ```
4. Start the game, or keep playing: the game reads the files when a game starts, and again a
   few seconds after you change them.
5. Open `cheats/codes-status.txt`. It lists every cheat in your files as **on** or **not
   supported**. Every cheat the game knows is on; there is no per-cheat switch in the game yet.
   To leave one out, delete its lines or put `#` at the start of them.

To turn every code off at once, set **Mods > Gameplay > Cheat codes** to off. To
stop using them, delete the files.

The codes work only in the game you host. In someone else's game, their settings decide.

**A cheat that's not supported.** `codes-status.txt` gives a reason, and for a code the game
doesn't know yet, the address it writes, such as
`main+0x123456 = 52800000 is not known yet`. Open a
[mod request](https://github.com/loremipsum1077/NSD3Recomp/issues/new/choose) with the cheat's
name, its code lines and that line. Codes that write to the heap, or that use conditions or
buttons (code types other than 0), can't be matched; ask for the effect as a mod instead.
