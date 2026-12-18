# Statistics

The overlay menu's **Statistics** page (`F10`, or a controller's two middle buttons; see
[the overlay menu](../OVERLAY.md)) shows lifetime counts for each hero you play: kills,
deaths, gold, rifts, damage and more (issue #442). Pick a hero at the top, or
**All heroes together** for your whole account.

It is always on, and costs nothing you would notice. Counting starts when you first play
with a build that has it: what you did before isn't known.

## What counts

Heroes count while they play in a game this machine runs: on your own, in local co-op, or
as the host of a LAN or online game. A hero who joins someone else's game counts nothing
there, because that game runs on the other player's machine (the host's statistics count
their own heroes only).

| Section | Counts |
|---|---|
| Overview | Time played, monsters killed, elites killed (champions and rares), treasure goblins, deaths, gold and blood shards picked up, legendary, set, ancient and primal items that dropped for you |
| Rifts and bounties | Nephalem Rifts completed, Greater Rifts completed in time, the highest Greater Rift with its time, bounties completed |
| Kills by type | Normal monsters, champions, rares, rare minions, uniques and bosses |
| Combat | Damage dealt, the biggest hit, critical hits and the share of hits that were critical, damage taken, healing received, potions drunk, health globes |
| Crafting and trading | Items salvaged, crafted, put through Kanai's Cube, legendary gem ranks gained, enchanted, transmogrified, bought and sold, crafting materials picked up |
| Kills by monster | Each kind of monster you killed, by its name |
| Killed by | Each kind of monster that killed you |
| Skills | Active class skill uses and damage by power, including effects such as legendary powers |

A kill counts for the hero who landed the killing blow (a pet's kill counts for its owner).
The search box above the last three lists narrows them by name.

**Reset statistics** (press it twice) forgets every hero's counts. The Skills list counts uses of your class's own active skills and damage from every power. A dash in Uses means damage was counted without a recorded use, for example damage from a legendary effect.

## Where they are kept

In `statistics.txt` in the save folder, a text file with one value per line. Deleting it
starts again from nothing; it is written about every 30 seconds while you play and when a
game ends.

## How it works

The game still has the statistics system its developers used to tune it, which counts
damage, healing, deaths, bounties, crafting and more for each player
(`SGameStatsPlayerCounterIncrement`) but keeps them only for the game being played.
`src/mods/stats.cpp` adds those up for each hero, along with kills (the kill hook the
[scripts](SCRIPTS.md) use, which knows each monster's rarity), currency and health globe
pickups, Greater Rift results and legendary drops, and saves them. The patches are in
`patches/X/Server/SGameStats.cpp.patch`, `SPlayer.cpp.patch` and the two
`LuaScript/` patch files; the page is `src/host/overlay_stats.cpp`.
