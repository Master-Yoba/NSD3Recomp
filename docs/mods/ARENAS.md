# 1.0 arenas

[Mods](../MODS.md) > 1.0 arenas

Diablo III's 1.0 PC release (2012) had PvP arenas the later game dropped. Their scenes,
models, collision, marker sets, textures, materials, lights, particles, weather and some
scenery actors are still on the 1.0 discs, and `tools/port10` converts
them to 2.7.7's layouts so the Loose Files mod can load them. Nothing of either game is in
this repository: the conversion reads your own copies, and its results stay in `build/`
and your save folder. Never commit them.

Four other 1.0 worlds that 2.7.7 lacks are ported the same way:

- `PVP_TrainingInn`: 1.0's PvP practice room, the Tristram inn with its barkeep, an
  artisan, a stash, six team starts and three level-60 training dummies.
- `PVP_TrainingGround`: a flat test field with a stash, three artisans and dummies of
  levels 5, 10 and 40.
- `a4dun_Spire_Diablo_TauntRealm`: Diablo's Taunt Realm, a four-tile Shadow Realm space
  in the Spire with Bile Crawler spawners and a Mallet Lord. 1.0 times it to a step of
  the Heaven_CorruptedArch quest, but nothing in its data sends heroes there.
- `Tod_LoadScreen`: the ruined cathedral room 1.0's title screen showed
  (`trDun_StartScreen`): a sarcophagus on a dais, stairs and a columned hall, lit and
  textured. 2.7.7 has neither the scene nor its model and collision. The 1.0 world of that
  name is the load screen's and does not place this scene; pairing the two is the porter's.
  It was only ever a backdrop: its navmesh is one flat floor, so the walls do not stop a
  hero, and there is nothing to do in it but look.

The training rooms keep the dueling world's rules and are left out of Nek's rotation (start
them with `D3_LOAD_WORLD` or the arenas tab's Play). The Taunt Realm and the title-screen
cathedral are built without the dueling flag and world script, with 2.7.7's Shadow Realm
and cathedral level areas. 2.7.7 has no
dummies of levels 5, 10 or 60, so those are its level-40 dummy, and the Taunt Realm's unique
Mallet Lord (gone from 2.7.7) is a normal one (`STANDINS` in `port10.py`).

The 1.0.x patches (to 1.0.7, build 14633) revised some arenas and added three. With the
patch archives in `build/D3C1.0/d3-update107us` (`base/`, `enUS/`, `Win/`, `Updates/`),
`port10.py update` applies them to the disc's files (`mpq.py`: the archives' encrypted
tables, zlib, bzip2 and LZMA sectors, and the bsdiff deltas, checked against their MD5s)
and keeps the 2,647 files whose contents change in `build/port10/update/`. From then on
`port` uses those versions; delete that folder to port the disc's again.

- Revised: `PvP_Keep_Arena` gets a fully textured forge model (the disc's is a grey box,
  so with the update it joins Nek's rotation), a new navmesh and collision, and 132
  markers with eight team starts. `PvP_Cald_Swr_Ver2`, `PvP_Neph_Arena` and
  `PvP_caOut_Arena_01` get new lighting, team starts and dressing.
- Added: `PvP_LeoricsGarden_Arena` (Leoric's manor gardens, 20 starts),
  `PvP_Zolt_Small_Arena` (Zoltun Kulle's halls, sand walls and torches, 20 starts), both
  in Nek's rotation, and `PvP_Duel_Box`, an untextured developer room with twelve duel
  destinations (left out). 1.0.7's `PvP_Duel_Small` and `PvP_Duel_Small_Multi` are not
  ported: 2.7.7 ships a world and tiles with those names.
- The patches' collision files are a later format (version 21: vertices as four floats
  around the mesh's centre, triangles as seven shorts); `convert.py` reads both. Zolt
  Small names a collision file (236090) the patches do not contain, so it has none. The
  new arena ambiences (241771 to 241773) are not in 2.7.7, so those arenas keep the
  template's, and the steam vents (`Pvp_SteamVents_Base`) and duel portal are dropped.
  The original Zoltun Kulle Arena, which 1.0.7 deleted, still comes from the disc.

You need: the 1.0 discs' contents in `build/D3C1.0` (`Tome-1`, `Tome-2`, `Tome-3`, each
with `Diablo III/Data_D3/PC/MPQs/<archive>.MPQ/<group>/<file>` extracted, and the Mac
client `Diablo III.app` on the first), your 2.7.7 dump in `game/2.7.7`, a build with
`-DD3_MOD_LOOSE_FILES=1`, and the Unicorn emulator for Python. Homebrew's Python refuses
`pip install` outside a virtual environment, so put Unicorn in one where setup looks for
it:

```bash
python3 -m venv build/port10/venv
```

```bash
build/port10/venv/bin/python3 -m pip install unicorn
```

Then, or with the mods page's "1.0 arenas" tab:

```bash
python3 tools/port10/port10.py setup --d3 build/macos/d3
```

```bash
python3 tools/port10/port10.py port PvP_Neph_Arena
```

```bash
D3_LOAD_WORLD=PvP_Neph_Arena build/macos/d3
```

In a game, Nek the Brawler in New Tristram (2.7.7's brawling) sends heroes to the ported
arenas instead of his own dueling world, each in turn from a random one. `port` writes
`arenas.txt` in the loose folder: the arenas that look finished are in his rotation, the
unfinished ones (below) are not; `D3_DUEL_ARENA=<world name>` picks any arena and
`D3_DUEL_ARENA=off` keeps his world. Each arena's area is called by its own name rather
than the dueling world's "Scorched Chapel": 1.0's name, read from your disc's
`LevelAreaNames` at port time, for the four that had one (Maze, Octagon, Pillar, Stairs),
and a plain one (`ARENA_NAMES` in `port10.py`) for the rest. The arenas are built from that world, so they
keep its rules: dueling turns on as a hero arrives, heroes start at the arena's start
markers, and they leave by teleporting to town. With the Cheats mod, the `brawl` command
(`<save>/cheats/commands.txt`) warps the hero as Nek does.

`setup` reads both versions' type tables (1.0's by running the 1.0 Mac client's start-up
code under Unicorn; 2.7.7's from the build), 2.7.7's file list and a few 2.7.7 files used
as templates into `build/port10/`. `port` converts an arena and every scene, model,
collision mesh, marker set, texture, material, light, particle effect, weather and
scenery actor it uses that 2.7.7 lacks, field by field from the two type tables, and builds a world for it from
2.7.7's dueling arena. `list` shows the 19 arenas (16 from the discs, 3 from the patches)
and the four other worlds;
`selftest` converts a marker set both versions ship and compares it with 2.7.7's copy.

What carries over and what does not:

- Models: 2.7.7 keeps vertices and indices outside the model's main block; 1.0's are
  moved there, unpacked. Collision trees are rebuilt from 1.0's triangles. Navmeshes are
  recompressed to 2.7.7's 16-bit form.
- Tiled arenas are laid out from their tiles' names, as 2.7.7's own Azmodan arena is
  (`E01_S02` style), or for PvP_Map2 by its grid (`x06_y04`, checked against where the
  tiles' walkable edges meet).
- The world keeps the 1.0 arena's environment: sky colour, post-processing, weather (its
  fog, colour correction and the lights that follow the player), ambient sound and
  reverb. Music 2.7.7 no longer has is converted with its sound bank, whose Ogg Vorbis
  samples are copied beside it (`SoundBank/<bank>/0000.ogg`), as 2.7.7 keeps its own:
  PvP_Neph_Arena plays 1.0's BlizzCon PvP track (`Music_A0_Blizzcon_PVP`). Only Ogg banks
  convert; 2.7.7 reads its other kinds from FMOD sample banks. The game opens sound files
  by path, through a callback that reads only its archives, so the mod's FMOD stand-in
  reads the folder's copies itself. An arena whose weather is
  1.0's `NoWeather` placeholder (PvP_Crypt_Arena_02, PvP_Garden_Arena) keeps the
  template's instead: NoWeather has no sun, and 2.7.7 lights a scene from its weather's
  sun, using the baked lightmap only as its shadow.
- Actors 2.7.7 no longer has are converted when they are scenery or an effect with only a
  model (`ACTORS` in `port10.py`): PvP_Map2's grey-box walls and buildings, the caOut
  arena's coals and the waypoint pieces in caOut and the sewer. Markers naming the others
  are dropped, and `port` lists them: the health-globe spawner (2.7.7 has no PvP one; its
  `PVP_HealingWell` is a placeholder with a Demon Hunter sentry's model), Keep's steam vents (they need animation sets), a
  barricade in each crypt and PVP_Pillar_01's test pressure plates (gizmos).
- Every ported world's start markers are given start-location numbers 2.7.7 names, as the
  game records only those as entrances and otherwise starts a hero at an arbitrary spot
  (the title-screen cathedral's start was numbered 170, which put heroes outside the room).
- Start markers become entrances 2.7.7's brawling can use: each gets a start-location
  number 2.7.7 knows, once per arena. Several 1.0 arenas number theirs 0 (the town's),
  repeat one or leave it out; those get free `PVP_Neutral_SpawnLocation` numbers. The mod
  also keeps the game from reading past an empty list when no entrance qualifies
  (PvP_Map2 has one start).
- Textures the arenas have that 2.7.7 lacks (PvP_Map2's and PvP_Octagon_Arena_01's main
  textures, the tiles' masks and baked lightmaps) are converted: DXT1, DXT3 and DXT5 with
  one face, including those whose first level is above 0 (they still store every level).
  1.0 stores each level's blocks split into planes (DXT1: all the colour
  endpoints, then all the selectors), which are put back together, as the 1.0 client does
  when it loads them; the levels are then tiled for the Switch's GPU and packaged as the
  NVN texture packages 2.7.7 loads. 1.0's colour lookup tables (uncompressed 512x512, 8x8
  tiles of 64x64) become 2.7.7's 64x64x64 volumes; `a2dun_zolt_color_A`, which both
  versions ship, converts to a byte-identical copy of 2.7.7's. Each scene's minimap
  texture (`mmap_<scene>`, found by name) is converted too. Other formats are listed by
  `port` as not converted.
- Seen in the game: all 16 load, draw and are lit by their own weather. Butcher, the
  sewer, caOut, Neph, both Zolt arenas, both crypts and the Maze look finished. Some were
  unfinished in 1.0 and look it: PvP_CraterST_Arena's ground, PvP_Garden_Arena,
  PvP_Keep_Arena, PVP_Pillar_01, PvP_Stairs_Arena_01 and PvP_Octagon_Arena_01 are grey boxes (untextured or
  placeholder materials in the 1.0 files), and Keep's own weather (a3Dun_Keep_A_Forge_PVP)
  has no sun, so it is very dark (1.0.7's Keep, above, is textured and uses the forge's
  weather). The seven arenas from the update load and draw as well. Map2, Maze, Octagon, Pillar and Stairs have no minimap:
  1.0 ships none for them. Players start where the 1.0 start markers put them, near the
  arena's corners. Nek sends heroes into each of the 16 without trouble. The converted
  actors load (caOut's waypoint bases load their model near the start), but none has
  been seen on screen yet; Map2's walls stand in one far tile (x05_y07).
