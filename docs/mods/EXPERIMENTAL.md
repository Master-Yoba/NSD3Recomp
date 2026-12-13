# Experimental

[Mods](../MODS.md) > Experimental

These rows are on **Mods > Experimental** in the game. Every mod is off until you switch it on there.
How settings are saved, restarts and `mods.txt`: [How mods work](SETTINGS.md).

- **Experimental**: mods that work but aren't finished yet, so expect rough edges. **Classless
  hero** is the first.
- **Classless hero** (setting `classless`, Mods > Experimental, off by default; issue #299):
  heroes can use every class's active skills. In the Skills menu, page left or right past a
  class's last skill category (the menu's elective paging, always on with this) to go
  through the other six classes' categories; the header names the class. Selecting a skill
  slot opens the class of the skill in it. The hero's class doesn't change, so gear, loot,
  paragon and passives stay its own. Other classes' skills play on the hero's own body with
  the nearest animation it has, so some look stiff and a few have none (Wave of Light, Bone
  Spear), but every kind we tried works: casts, channels, movement and melee. They cost the
  hero's own resource, scaled by the size of the two classes' pools (a 40 Arcane Power
  Meteor costs a Barbarian 40 Fury, a 150 Mana Zombie Charger about 20) and never more than
  three quarters of the pool. Skills that make another class's resource don't fill yours,
  Necromancer corpse skills need corpses only Necromancers' kills leave, and Vault leaves a
  Demon Hunter afterimage. Turned off, other classes' skills leave the skill bar the next
  time the hero loads. In co-op the host's setting decides. `classless = swap` (not in the
  menu) is the body-swap prototype: the hero takes the skill's class's body while using it.
  `src/mods/classless.cpp`.
