# Designer Menu and developer tools

[Mods](../MODS.md) > Designer Menu and developer tools

These are on the pause menu's **Designer Menu** (F8), and build options for testing.
How settings are saved, restarts and `mods.txt`: [How mods work](SETTINGS.md).

**The Designer Menu.** In a game, **Designer Menu** on the pause menu, above Quit, F8, or both
sticks pressed in together (L3 + R3) opens the rest: **Cheats** (with the Cheat keys row
on), **Quests**, **Season themes** (every theme in use marked `[on]`; each row turns its theme on or off, so several stack) and **Music**, the
developer pages described under `D3_MOD_DEV_TOOLS`. Its settings pages moved to Options.

| | |
|---|---|
| ![The pause menu, with Designer Menu above Quit](../images/mods-menu-pause.jpg) | ![The Mods menu's pages: Cheats, Quests, Gameplay, Picture, World and events, Music](../images/mods-menu-pages.jpg) |
| ![The Gameplay page: run speed, camera distance, the chase camera, the mouse and the quality-of-life changes](../images/mods-menu-gameplay.jpg) | ![The Picture page: frame counter, frame cap, vsync, sharpen and the filters](../images/mods-menu-picture.jpg) |
| ![The World and events page: the season and events on the left, the season themes on the right](../images/mods-menu-world.jpg) | |

The page headings are still the designer menu's own ("Game specific console commands",
"Quick options"): they are in the game's layout data, not its code.

- `-DD3_MOD_CHEATS=1`: cheats for testing. In the game, F1 raises the hero to level 70,
  F2 adds 100 paragon levels and F3 adds 10,000,000 gold. While the game runs, the Mods
  page's Cheats tab can do the same, add any amount of gold, give any item, found
  by its in-game name, unlock Kanai's Cube, count greater rifts up to a tier as cleared
  solo (which opens Challenge Rifts), and give Horadric Caches from any act (for
  the game's current difficulty). Everything goes
  through the game's own level-up and item code (`src/mods/cheats.cpp`), so it is
  saved with the hero like anything earned. The page and the game exchange small
  files in `<save folder>/cheats/`; if you start the game yourself with a different
  `D3_SAVE_DIR`, write commands to that folder's `cheats/commands.txt` instead
  (`level 70`, `paragon 100`, `gold 1000000`, `item Unique_Helm_002_p1`, `cube`, `rifts 70`,
  `cache 3 5` for five act III caches, `spawn X1_LR_Boss_MorluSpellcaster_Ice boss`).
  The file is one command per line; the game runs it within a second or so once a hero is in
  a game, then deletes it. This works with the cheats setting off too.
  **`cheats/items.json` is only a list**: every item's game name (`"name"`, what `item` takes),
  in-game name, and whether it drops. The game writes it again each time you play and never
  reads it, so editing it doesn't change what drops; give yourself the item instead, such as
  `item ChallengeRiftRewardBag` for a Challenge Rift Cache.
  For testing files made in the Asset Studio there are also `effect <EffectGroup name>
  [every <seconds>]` (plays an effect group on the hero, `effect stop` ends the repeat),
  `skill <Power name> [<slot 0-5> [<rune A-E>]]` (puts a skill on the hero's skill bar, as a
  quest script does) and `numbers on|off` (floating damage numbers, the game options' box). The
  Cheats tab can also spawn any monster beside the hero by its actor name, as normal,
  champion, rare or boss; it suggests Rime, the ice rift guardian of the BlizzCon 2017 rift.
  Its Game rules section switches, while the game runs, the rules each kind of game is made
  with (the campaign, the PvP arenas, Challenge Rifts): reveal the minimap, health bars over
  monsters, no durability loss, gold for every kill, vendors that restock on talk, no
  experience, no Area Damage, and turning off town portals, headstones and the like. The
  page writes them to `cheats/rules.txt` in the save folder and they stay for later games;
  rules that would lose saves are not offered. Turn it off
  with `-DD3_MOD_CHEATS=`.
- `-DD3_MOD_LOAD_WORLD=X1_TEST_ChallengeTestWorld`: skip the menus and start in a
  developer test world that ships with the game but can't be reached in normal play
  (`X1_TEST_ChallengeTestWorld`, or `Axe FlatWorld`, a flat test map; any world's SNO
  name works). The game's own developer loader makes a throwaway account and hero for it,
  so your heroes are not loaded or changed. `D3_LOAD_WORLD=<name>` overrides it when
  starting the game (empty for the menus). `PvP_Duel_Small` is the PvP dueling world, a
  foggy graveyard and ruined village the Switch never sends you to. `D3_SCENE_SWAP=245724:345754`
  with `X1_TEST_ChallengeTestWorld` replaces that world's one scene with an unused test
  scene: `345754` is `x1_westm_Monster_Affix_Test`, a Westmarch courtyard on a cliff, and
  `121112` is `Test_EventLeavingLevelArea`, a bare test floor. The game's file list leaves
  both scenes out, so the mod adds them when the list is read. `D3_SUBSCENE=<n>` is
  the `-subscenes` option of Blizzard's PC builds, which the release still honours but
  never sets: each scene cluster of a random dungeon takes its sub-scene variant `<n>`
  (the rooms and set pieces placed in it) instead of a random one. Clusters with fewer
  variants pick at random as usual; the release would leave them empty.
  Local PvP: `D3_GAME_TYPE=tdm` starts the world as 1.0's team deathmatch, a game type
  2.7.7 still has but never offers: heroes are split into two teams, a pregame countdown
  leads to a ten-minute round, each kill scores for the killer's team, and the first to
  300 or the higher score at time wins. `D3_PLAYERS=<2-4>` starts that many local heroes,
  one per controller, and `D3_CLASS=monk` (or `dh`, `barb`, `wiz`, `wd`, `crusader`,
  `necro`) makes them all that class; they start with nothing equipped, so a Monk, who
  needs no weapon, can fight at once. For example
  `D3_LOAD_WORLD=PvP_Duel_Small D3_GAME_TYPE=tdm D3_PLAYERS=2 D3_CLASS=monk` with two
  controllers. `D3_EXTRA_PADS=1` shows a second controller that presses nothing, to try it
  with one, and `D3_PVP_LOG=1` prints the match's state every five seconds. 2.7.7 lacks
  some of 1.0's PvP data, so the mod builds health bars from the normal template, and the
  countdown's freeze and the round end's buffs are skipped (their powers are gone). The
  players share one screen and camera. `src/mods/dev.cpp`; turn it off with
  `-DD3_MOD_LOAD_WORLD=`.
- `-DD3_MOD_BLIZZCON=1`: the BlizzCon show-floor demo, as `-blizzcon` starts it: an
  offline party of level-70 demo heroes, and Continue goes straight into a Greater Rift.
  Your own heroes are not changed (the game's settings file may be). The demo's title
  screen loaded fewer UI files than 2.7.7's game screens need, so the mod loads the usual
  set. Turn it off with `-DD3_MOD_BLIZZCON=`.
- `-DD3_MOD_DEV_TOOLS=1`: hotkeys for views Blizzard's developers used, which the game
  still draws once switched on. F5 cuts to a fixed camera looking at the hero from the
  front, for screenshots (the game's own, unsent, screenshot view); F5 again goes back.
  F6 shows the name of what the primary skill would hit at the top of the screen (the
  release build has no names, so it shows a code). F7 shows the left stick's position,
  magnitude and dead zone. The Mods menu (F8 or L3 + R3, with or without this mod) is the designer
  menu, a developer menu whose layout, screen and button code the release still has: Character, Quest, Game, Console, Quick
  Options and Music pages. Its entry lists and every command they ran were dropped, so
  the entries are new: with `D3_MOD_CHEATS` they run cheats-page commands (level 70,
  +100 paragon, gold, the cube, caches, spawning Rime), and the quick options switch the
  F5-F7 views. The Quest page (locations, bosses, quest steps) and the Music page fill
  themselves from game data as the original did, but what they ran was a developer
  console command, which this build does not have, so choosing one only logs it.
  F9 is a free camera: it starts where the game's camera is, and the controller then
  flies it instead of moving the hero. The left stick (WASD) moves along the view and
  sideways, the right stick (IJKL) turns, R or ZR (2, 4) rises, L or ZL (1, 3) sinks, and
  holding A (Space) goes four times as fast. F9 again gives the controller back and
  returns to the normal camera. The hero stays where they are, and only what the game
  has loaded around them is drawn, so far away there is nothing to see, unless the Cheats
  tab's "Keep the whole map running" game rule (`KEEP_ALL_SCENES_ACTIVE`) is on: then
  every scene of the world is loaded (a big world takes up to a minute) and the camera
  can see all of it. It is the game's static camera view, moved every frame.
  `D3_FREECAM_CENTER=<distance>,<degrees down>[,<yaw>[,<degrees a second>]]` starts it
  looking at the middle of the world (a negative distance is times the world's width),
  circling it with a speed, for flybys; `D3_FREECAM_NOFOG=1` turns the fog off, and
  `D3_FULLBRIGHT=1` lights the whole world from above, as dungeons draw black away from
  the hero.
  The free camera is also a photo mode. X (E) hides the HUD, Plus (Tab) pauses the game,
  up and down on the d-pad (arrow keys) zoom by narrowing or widening the field of view,
  left or right switches a grayscale filter, and holding B (Escape) slows the camera for
  small moves. Y (Q) takes a photo three times the window's size each way (4800x2700 at
  the usual 1600x900): the game's own tiled-screenshot setting, left from Blizzard's PC
  tools, draws one ninth of the view per frame and the tiles are stitched together.
  Minus (Backspace) takes a map: the area around where the camera looks, straight down
  with no perspective, square to the world, one tile per frame, brightened so the layout
  reads. The game pauses and the HUD hides while either is taken (a few seconds), and the
  edge-darkening colour pass is left out so the tiles meet cleanly. Pictures go to
  `~/Pictures/Diablo III` (`D3_PHOTO_DIR` to change it). `D3_PHOTO_TILES` (3) sets the
  photo's size, `D3_MAP_SIZE` (360) and `D3_MAP_TILE` (60) the map's width and the width of
  one tile in world units (the hero is about 2 tall), `D3_MAP_HEIGHT` (120) how far above
  the hero the map camera sits, and `D3_MAP_GAMMA` (55, in percent; 100 for none) how much
  the map is brightened. A whole town fits in about `D3_MAP_SIZE=700`, and
  `D3_MAP_SIZE=world` maps every scene of the world (`<width>x<height>` gives another
  shape). Only what the game has loaded is in a map, which in towns is all of it; with the
  whole map running it is the whole world. `D3_PHOTO_MAX` (16384) caps the picture's
  longer side.
  `src/mods/dev.cpp`, `src/mods/designer_menu.inc`; turn it off with `-DD3_MOD_DEV_TOOLS=`.
- Test items: with the cheats on, the Cheats tab's item picker also lists the items
  Blizzard marked test-only or art-test (`ThorTest_Mojo`, `Sword_1H_PvP_70`,
  `Art_Test_Bow_1`, the 4v4 PvP amulets and about 400 more; choose "All items", as
  they have no rarity). Most have no in-game name.
- `-DD3_MOD_LOOSE_FILES=1`: game data files are read from `loose/` in the save folder
  (or the folder `D3_SNO_DIR` names) before the game's archives. A file there is found by
  its group's folder and SNO number (`Worlds/102100.wrl`, `Scene/100826.scn`) and replaces
  the game's copy; a copy in a folder named for the game's language
  (`Font/enUS/72350.fnt`) is taken first, for files whose localized copies share a number; one with a new number is added to the game's file list when the
  folder's `index.txt` names it (`<group> <SNO> <name>` per line). With the mod on,
  `D3_LOAD_WORLD=<world name>` starts the game in a world, and `D3_DUMP_TYPES=<file>`
  writes the game's type descriptors as JSON and quits (for `tools/port10`);
  `D3_LOOSE_LOG=1` prints each file the game opens from the folder. Cutscenes are found
  by their path in the archives (`Data_D3/Locale/enUS/Cutscenes/<name>.ogv`), as the PS4
  pack writes them.
  `src/mods/loose_files.cpp`; turn it off with `-DD3_MOD_LOOSE_FILES=`.
