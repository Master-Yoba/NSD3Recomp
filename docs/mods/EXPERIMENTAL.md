# Experimental

[Mods](../MODS.md) > Experimental

These rows are on **Mods > Experimental** in the game. Every mod is off until you switch it on there.
How settings are saved, restarts and `mods.txt`: [How mods work](SETTINGS.md).

- **Experimental**: mods that work but aren't finished yet, so expect rough edges. **Classless
  hero** was the first.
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
- **AI heroes** (setting `ai_heroes`, 0 to 3, Mods > Experimental, off by default; issue #552):
  heroes of any class that play beside yours by themselves, like followers. Each one is a local
  co-op player whose controller the port plays, so its level, gear, sets, gems, skills and paragon
  all work as yours do.
  - **Joining**: a few seconds into a game each AI hero joins as player 4, then 3, then 2. The first
    time, you make its hero with your own controller; after that it brings the hero it played
    last. **Choose AI heroes each time** (`ai_hero_choose`) asks every time instead. Backing out
    leaves it out until the next game. They can't join inside a Greater Rift, a boss fight or a set
    dungeon (the game's rule for co-op), so let them in first. Set to Off, they leave.
  - **Gear and skills**: **Play as** (`ai_hero_control`) moves your controller to an AI hero, and
    its inventory, skills and paragon open as they do for you. To hand over an item, drop it and
    pick it up as the AI hero. Your own hero plays by itself meanwhile. The setting goes back to
    your hero when the game starts. Empty skill slots are filled with starter skills; the skills
    you choose are kept.
  - **What they do**: fight what is near you, keep their distance if they are ranged, step out of
    dangerous ground, drink potions and follow you. A fallen one gets up after ten seconds; when
    you fall and one still stands, press X (Ally) to get up beside it. When everybody is down you
    decide. They don't open chests, pick up gear or talk to people. The camera follows you, and one
    that falls off the screen is brought back.
  - **Good to know**: this is co-op to the game, so monsters get co-op health and the Templar,
    Scoundrel and Enchantress stay home. AI heroes save in profiles of their own, apart from your
    heroes and stash. A real controller always takes its slot first. They do nothing while somebody
    from another machine is in the game. The mouse still aims from your own hero, so use a
    controller or the keyboard to play an AI hero.
  `src/mods/ai_heroes.cpp`.
