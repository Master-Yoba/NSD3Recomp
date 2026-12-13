# Scripts

[Mods](../MODS.md) > Scripts

Write your own mods as **Lua scripts**: plain text files the game runs while you play, with no
recompiling and no setup run. Change a script and the game loads it again within two seconds.
How settings are saved, restarts and `mods.txt`: [How mods work](SETTINGS.md).

## Getting started

1. Start the game and load a hero into a game once. It makes a **`scripts`** folder beside your
   saves (the folder with `mods.txt` in it), with a `README.txt` and an **`examples`** folder.
2. Copy an example from `scripts/examples/` up into `scripts/`, for example `gold_per_kill.lua`.
   Every `.lua` file directly in `scripts/` runs; the examples folder is only for copying.
3. Play. `scripts/status.txt` lists each script and whether it is running, and the game's log
   (`d3.log`, or the game's error output where there is no log file) has a `scripts:` line for
   everything they do and every error.

To stop a script, move it out of the folder, or untick it on the **Scripts** page of the overlay
menu (F10, or the controller's two middle buttons together).

## The rows

These rows are on **Mods > Scripts** in the game, and on the overlay menu's **Scripts** page, which
also lists each script with a box to turn it on or off.

- **Lua scripts** (setting `scripts`, on unless turned off): run the scripts in the folder.
- **Script messages on screen** (setting `scripts_messages`, on unless turned off): show
  scripts' messages (`d3.message`) and errors over the game. They always go to `d3.log`.
- The overlay's boxes are the setting `scripts_off`: the file names turned off, comma-separated.

## The examples

They are in this repository's [`docs/scripts/`](../scripts/) too.

| Script | What it does |
|---|---|
| [`welcome.lua`](../scripts/welcome.lua) | Says hello as a game starts, with the hero's level and world |
| [`gold_per_kill.lua`](../scripts/gold_per_kill.lua) | Extra gold for each kill, more for elites and bosses and on higher difficulties |
| [`kill_streak.lua`](../scripts/kill_streak.lua) | Kills close together build a streak; 10, 25, 50 and 100 give bonus experience |
| [`level_up_message.lua`](../scripts/level_up_message.lua) | Cheers each level and every 100th paragon level, with a Bottomless Potion of the Diamond every 10 levels |
| [`regenerate.lua`](../scripts/regenerate.lua) | Out of a fight, heroes heal 5% of their life a second |
| [`unlimited_resource.lua`](../scripts/unlimited_resource.lua) | Keeps every resource full, the same as the Unlimited resource row |

## Writing a script

A script is Lua 5.1. Its first line, when it is a comment (`-- Gold for every kill`), is its
description on the Scripts page. The file runs once as it loads; after that the game calls the
**event functions** it defines:

| Event | When |
|---|---|
| `OnLoad()` | The file has just run (also after each reload) |
| `OnGameStart()` / `OnGameEnd()` | A game began (heroes are in it) / ended. A script loaded during a game gets `OnGameStart` at once |
| `OnHeroJoin(hero)` / `OnHeroLeave(hero)` | A hero came into the game (the first one too) / left |
| `OnUpdate(seconds)` | Every server update (60 a second), with the seconds since the last |
| `OnSecond()` | Once a second |
| `OnKill(monster, killer)` | A monster died. `monster` is a table: `id`, `name` (its actor's name), `elite` (true for champions, rares, uniques and bosses), `rarity` (`"normal"`, `"champion"`, `"rare"`, `"minion"`, `"unique"`, `"boss"`), `level`, `x`, `y`, `z`. `killer` is whoever controls what killed it (the hero for their pets and followers), or nil |
| `OnLevelUp(hero, level)` | A hero gained a level (once for a jump of several, with the new level) |
| `OnParagonUp(hero, paragon)` | A hero gained a paragon level |
| `OnWorldChange(hero, world)` | A hero arrived in another world (its name, such as `trOUT_Town`) |

Heroes, monsters and items are **numbers** (the game's actor ids). They stay valid while the actor
is in the game; a function given one that is gone returns `nil` (or `false`).

```lua
-- Double gold for elites
function OnKill(monster, killer)
  if monster.elite and killer and d3.is_hero(killer) then
    d3.add_gold(killer, 1000)
    d3.message("Elite bounty: 1000 gold")
  end
end
```

### The d3 functions

| Function | Returns / does |
|---|---|
| `d3.heroes()` | A list of the heroes in the game |
| `d3.hero()` | Player one's hero, or nil outside a game |
| `d3.exists(a)`, `d3.is_hero(a)`, `d3.is_monster(a)`, `d3.is_elite(a)`, `d3.is_alive(a)` | true or false |
| `d3.name(a)` | Its actor name, such as `"Barbarian_Male"` for a hero or `"ZombieSkinny_A"` for a monster |
| `d3.world(a)` | The name of the world it is in |
| `d3.position(a)` | `x, y, z` |
| `d3.level(a)` | Its level |
| `d3.paragon(hero)` | The hero's paragon level |
| `d3.health(a)` | Life now and the most: `life, most` |
| `d3.set_health(a, value)` | Sets life, between 1 and the most (it can't kill) |
| `d3.resource(hero [, 2])` | Resource now and the most (`2`: the second pool, a Demon Hunter's Discipline) |
| `d3.set_resource(hero, value [, 2])` | Sets it, between 0 and the most |
| `d3.gold(hero)` / `d3.add_gold(hero, n)` | Gold; `n` below 0 takes gold away (never below none) |
| `d3.add_xp(hero, n)` | Grants experience, through the game's own level-up |
| `d3.give_item(hero, name [, count])` | Gives up to 50 of an item by its game name; returns how many. `<save>/cheats/items.json` lists every name |
| `d3.get(a, "Attribute")` / `d3.set(a, "Attribute", value)` | Any of the game's attributes by name, such as `"Gold_Find"`, `"Movement_Scalar"` or `"Resource_Cur#Fury"` (a name, `#`, then its parameter; the resources are `Mana`, `Arcanum`, `Fury`, `Spirit`, `Hatred`, `Discipline`, `Essence`, and `Faith` for a Crusader's Wrath). Attributes the game works out from others (the `_Total` ones) are recalculated by it, so set the parts |
| `d3.monsters_near(a, radius)` | A list of the living monsters within `radius` feet (at most 300) |
| `d3.command(line)` | Runs a line of `cheats/commands.txt` for player one (`"level 70"`, `"spawn ..."`, `"goto elite"`; the list is at the top of `src/mods/cheats.cpp` and on the [Designer Menu](DESIGNER-MENU.md) page) |
| `d3.message(text [, seconds])` | Shows text over the game (4 seconds unless given) and logs it |
| `print(...)`, `d3.log(...)` | Writes to `d3.log` |
| `d3.setting(name)` / `d3.set_setting(name, value)` | Reads or chooses a mod setting (the names in [How mods work](SETTINGS.md)), as the menus do. Scripts can't change the `scripts` settings |
| `d3.time()` | Seconds since the game started |
| `d3.difficulty()` | 0 on Normal, one more for each difficulty after it (Torment 1 is 4) |
| `d3.script` | The script's file name |

Scripts also have Lua's `string`, `table`, `math` and `coroutine` libraries. Each script keeps its
own variables between calls, but they start afresh when the file is loaded again or the game
restarts. A script added while the F10 menu is open shows on its Scripts page once the menu is
opened again; the pause menu's rows take effect when you go back to the game.

## Safety and errors

- **No files, no programs.** Scripts have no `io`, `os`, `package` or `debug`, and no `dofile`,
  `loadfile`, `load`, `loadstring`, `require` or `string.dump`, so a script someone shares can't
  read or change your files or run anything. Only source text is loaded, never compiled Lua.
- **Each script is on its own.** It has its own Lua state, apart from the game's own scripts and
  from the other scripts, with at most 64 MB of memory.
- **Errors stop the script, not the game.** A script error (or a call that runs more than about five
  million Lua steps, such as an endless loop) is logged, shown on screen, and the script stops
  until you save its file again. The Scripts page shows why it stopped.

## Multiplayer

Scripts run where the game's server runs: in single player and local co-op on your PC, and in an
online or LAN game on the **host's** PC, where they reach every hero in the game, as the cheat
rows do. As a guest in someone else's game your scripts do nothing.

## How it works

`src/mods/scripts.cpp` runs the scripts from the server's update (the same place as the cheats in
`src/mods/cheats.cpp`), with the game's own Lua 5.1. The kill event comes from a patch to the
game's kill event (`patches/X/Server/LuaScript/ScriptEvent.cpp.patch`); level, paragon, world and
hero changes are watched each update. Messages are drawn by the overlay (`src/host/overlay.cpp`).
Builds without the overlay (Android, iOS) run scripts but show messages only in the log.
