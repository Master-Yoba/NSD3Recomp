# Offline campaign controller

The test drives a new Barbarian through the Normal campaign to the Skeleton King.
The pilot uses deterministic Python rules, quest stages, a local graph of paths
the hero has walked, and the ordinary controller bindings. It runs outside the
game and requires no model or network service. Character creation and the
first-run screens are separate from the campaign test.

## Reproduce on macOS

1. Follow AGENTS.md for a private desktop build with the validated PS4 data,
   private decomp inputs, a new empty test save, and the Metal renderer. Configure
   with `-DD3_NO_SWITCH=ON -DD3_MOD_LOOSE_FILES=1 -DD3_MOD_CHEATS=0 -DD3_MOD_LAN=0
   -DD3_MOD_RENDER_SIZE=1920x1080`. Keep the default controller bindings,
   English text, and default UI scale. Never run another game instance alongside
   this one. Do not use a real save.
2. From the worktree, set `BUILD` to the private build directory. Use the same
   launch environment as for the PS4 desktop build. Add these variables in
   the shell that starts both the game and the pilot.

   ```sh
   export D3_CAMPAIGN_QA="$(mktemp -d)"
   export D3_INPUT_FILE="$D3_CAMPAIGN_QA/buttons"
   touch "$D3_INPUT_FILE"
   echo "$D3_CAMPAIGN_QA"
   "$BUILD/d3" >"$D3_CAMPAIGN_QA/game.log" 2>&1 &
   ```

3. Complete the prompts, create a Barbarian, select local-only Normal campaign,
   The Fallen Star, and start the game. After the introduction verify the first
   line of `observe` shows level 1 and the second line shows `I 0 60`. Start the
   controller and leave all input devices alone.

   ```sh
   python3 -B tools/campaign_qa.py "$D3_CAMPAIGN_QA" >"$D3_CAMPAIGN_QA/pilot.log" 2>&1
   ```

4. Stop early with Ctrl+C or create a file named `stop` in the observation
   directory. The default deadline is three hours. Set `--seconds` to adjust.
   `--real-minutes 40` gives up when the whole run, both halves together, has taken 40 real
   minutes (an 8x run takes about 20). It prints the quest it was on and exits with status 3.
   The controller exits with status 0 after the monster death and the quest
   transition. Timeout or a stop request returns status 1. Close the game
   normally. Use a different empty observation directory for each test.

## Continue through Act I

For a continuation test, use the same private desktop Barbarian after the
Skeleton King, with a **new empty observation directory** on relaunch.
Select Continue in the campaign. Verify the intended hero and quest in the
client before starting the controller. The development run resumed in New
Tristram at level 9. A restart deep inside a generated dungeon loses the
exploration graph and the location of the entrance.

```sh
python3 -B tools/campaign_qa.py "$D3_CAMPAIGN_QA" --act-one --seconds 28800 >"$D3_CAMPAIGN_QA/pilot.log" 2>&1
```

This mode reads the campaign act and zone from `W`, plus any visible `P`
map pins. It follows fixed landmarks on the outdoor roads and uses local
exploration for generated rooms. A successful exit requires both a `butcher`
record from the solo campaign kill hook with matching killer and hero IDs
and act 100 (Act II). Don't reuse a record
from another run.

At level 12 the pilot reads checkmarks in the skills wheel and attempts
Cleave with Rupture, Rend with Ravage, Ground Stomp with Deafening Crash,
and Ruthless. The early skill choices follow the
[Icy Veins Barbarian leveling guide](https://www.icy-veins.com/d3/barbarian-leveling-build-guide).
It uses Overpower at close range. Gear checks include armor and the off hand.
It can trade recovery for large damage and toughness improvements. A maximum
damage and recovery gain can also justify changing weapons before reviewing
the off hand. Near capacity it checks the visible inventory rows for redundant
items, marks candidates with R3 and uses the merchant's Sell Junk action.
This sells all marked items, including any marked earlier on the test hero.
Check the occupancy counter before and after a visit.

Before the Butcher the pilot can return to Tashun for Repair All. It looks
for a main hand with three damage arrows, tolerating up to two toughness
arrows and one recovery arrow lost. It checks a second view of the weapon
list, can identify the first helmet and compare it, and switches from
Cleave to Frenzy with Sidearm. The boss room has two healing wells. When
health gets low the pilot tries to move around the Butcher toward a well.
After the rescue, it confirms travel only near the Caravan Leader during
the final Return to Tristram step. Allow the cinematic to finish.

### Development run

The same level 9 Barbarian reached level 18. After four deaths to the
Butcher, the test hero repaired gear and equipped a two-handed mace and
Leoric's Crown. Damage went from 63 to 140, toughness from 2573 to 2562,
and recovery from 107 to 153. The next attempt earned direct kill credit
and the campaign awarded QuestsAct1Complete after caravan travel.

This was a live development run. Routes and inventory sequences were
updated during play, including stepping through the pre-boss menu inputs.
The final combined controller has not been replayed end to end. Some
junctions and cell approaches use landmarks from this particular layout.
A new seed, timing changes or a popup covering the menu can alter results.

## The faster pilot

`tools/campaign_scout.py` is the default since the first Act I run. `--classic`
brings back the first pilot for comparison. It keeps the first pilot's quest
rules and changes how they are carried out:

- **Routes.** `src/mods/campaign_nav.inc` keeps a map of the floor of every room
  that has loaded, with ledges and slopes, and plans a path on it. The pilot asks for a place, or
  for the nearest unexplored edge, instead of probing sixteen directions. A gate
  that stays shut three times counts as a wall for four minutes.
- **Exits.** It remembers exits it has seen, also on another floor, and leaves
  the two false crypts by name.
- **Gear and skills.** `src/mods/campaign_gear.inc` lists the backpack with the
  game's own damage, toughness and recovery comparison, and takes one request at
  a time from the file `act` (`equip`, `junk`, `identify`, `skill`, `passive`,
  `close`). These send the same requests as the menus but do not open them, so
  this pilot does **not** test the inventory or skill menus. Use `--classic` for that.
- **Build.** Rend (Ravage at 11), Ground Stomp (Wrenching Smash at 18), Overpower,
  Frenzy from 11, Leap, then Sprint at 16, and Ruthless. Skills are used when they
  are ready instead of on a timer.
- **Getting stuck.** It closes a menu that a conversation opened, rolls, and after
  about 25 seconds takes a town portal and returns by the waypoint.

### Game clock

`D3_CAMPAIGN_SPEED=1` to `8` runs the game's clock faster than the wall clock. It
only works together with `D3_CAMPAIGN_QA`. Simulation steps stay 1/60 s, so more of
them run in each drawn frame. At 8 set `D3_FPS_CAP=240`, or presses become too
short for the game to see. Compare runs by game time (the first number in
`pilot.log`, in milliseconds), never by wall time. The client normally runs at most
two steps a frame and drops the rest, while the server drops nothing. The observer
turns that limit off, or the hero walks at half pace. Walking covers about 20 units a
second at any speed setting.

### Results

| Game minutes, level 1 to the caravan | First pilot | Run A | Run B | Run C |
|---|---|---|---|---|
| Up to the Skeleton King's death | 112 | 43 | 53 | 44 |
| From there to the caravan out of Act I | 229 | 98 | 87 | 112 |
| Total | 340 | 140 | 140 | 157 |
| Deaths | 5 | 0 | 0 | 0 |

The first column is a development run that was repaired while it played. The others ran
from level 1 without intervention, each on its own random layout, at 8 times speed.
Only run C used the final code and went on into Act II. It took 20 minutes of real time.
Runs A and B crashed when the film after the caravan began, which is fixed in
`patches/X/Client/Cutscene.cpp.patch`. Two more runs between B and C stalled in side
caves near the fallen star, which the pilot now leaves at once. A layout not seen
before can still stall it.

## What to check

- The hero header in `observe` includes the monotonic tick, world, x, y, z,
  current and maximum health, level, alive flag, and actor name. Subsequent
  lines contain backpack occupancy, dialog/potion/revive state, 16 terrain
  probes, quests, an optional minimap marker, and nearby client actors.
  Actors within 65 world units can be off camera. Static terrain queries and
  the game's client pathfinder help aim the left stick. The pilot remembers
  doors and first enemy sightings, then follows its own footsteps back to
  possible unexplored corridors.
- The pilot atomically replaces `pad` with the observed tick, world, requested
  direction, and button. A command expires after 220 ms of game time or 100 ms of
  real time, whichever is longer, and the host releases
  each gamepad sample within 120 ms. The client checks offline solo state
  before reading it. The pilot also requests short right-stick dodges through
  the input file after extended periods without movement. On the way to
  the Templar it can return to town and reenter via the waypoint to escape
  furniture. Keep the observation directory private.
- On a drop, the pilot opens Quick Equip and asks the Metal renderer for a
  screenshot via the existing input file. The macOS `sips` tool reads a crop.
  The pilot scores gains in damage, toughness and recovery. It marks
  strictly inferior comparisons as junk and keeps most mixed comparisons.
  During the Cathedral and Royal Crypts search it also opens inventory once
  per level when safe. It compares the first four visible Main Hand rows,
  preferring damage increases that also preserve toughness.
  It checks the first chest and belt offers at Tashun's shop. With marked junk
  and four or fewer free slots on the supported Cathedral and Royal Crypts
  objectives, it attempts a round trip using Town Portal and Sell Junk.
  It never sells an individual item by scrolling through the inventory.
  These are UI heuristics. Inspect the captured images and the backpack
  counter to verify actual results. Captures consume disk space.
- The solo campaign monster death hook writes the monster SNO, victim, killer,
  and hero IDs to `kill` and logs `campaign-qa: Skeleton King killed`.
  Compare the last two IDs to check direct hero credit. The pilot also
  requires quest 72061 to reach step 48, Enter the Desolate Chamber.
  A missing boss or a transition alone does not qualify.
- The AI has specific knowledge of the early campaign and fixed landmarks.
  Generated layouts, combat interruptions and unexpected menus can still
  stall it. Read the last action in `pilot.log` alongside the latest
  observation and screenshot. This is not a general full-game solver.

Run `python3 -B tools/test_campaign_qa.py -v`, `test_campaign_scout.py` and `test_campaign_act2.py` for
synthetic decision tests.

## Act II

Start from a save that has just finished Act I, with the hero in the Act II camp:

    python3 -B tools/campaign_qa.py <observation directory> --act-two --real-minutes 40

The run ends with `Act III reached`. `tools/campaign_act2.py` holds no route through the act.
The observer says what the current step waits for and where every portal leads, and the pilot
searches for that. `HINTS` covers only what the game does not say, such as who to meet first or
which cellar a lever belongs to. Places in it are starting points: a door that is not there is
crossed off and searched for. Extra lines in `observe`:

| Line | Meaning |
| --- | --- |
| `V <level area>` | where the hero is |
| `Y <level area>` | where the waypoint map suggests going |
| `T <quest> <type> <count> <done> <target>` | one aim of the current step |
| `D <actor> <world> <level area>` | where a portal leads |
| `C <actor> <sign> <quest actor>` | the sign over someone's head: 1 quest, 3 gossip, -1 none |

The hero has to walk up to Adria at the sewer entrance after the evacuation. Only then do she and
Leah follow to the palace gate, which Leah opens. Belial's last form stands beyond the edge of the
floor, so no walking route to him exists.

A barricade or breakable wall within reach is listed as an enemy (`E`), because only blows open it.
Side caves the step has no use for are left by town portal.

Four runs in a row from different saves, at 8 times speed with nobody helping: 12 to 15 real minutes
(89 to 113 game minutes) each, no deaths, level 24 to 26 at the end.

`echo floor >> act` in the observation directory writes the known floor to `floor` and everything
that exists in the world to `monsters`.

## Acts III to V

`--act-three`, `--act-four` and `--act-five` do the same from a save that has just finished the act
before. They share Act II's pilot; `tools/campaign_act3.py` to `campaign_act5.py` add only hints.

## The whole game

With a new level 1 hero in New Tristram:

    python3 -B tools/campaign_qa.py <observation directory> --campaign --seconds 200000 --real-minutes 300

`--campaign 3` starts at Act III, and so on. The run ends with `Act V done` once Malthael is dead.

Two runs from level 1 to Malthael's death had nobody helping, at 8 times speed. The first had no
deaths, the second eight:

| Reached | Real minutes | Level | Real minutes | Level |
| --- | --- | --- | --- | --- |
| Skeleton King dead | 6 | 9 | 7 | 9 |
| Act II | 17 | 16 | 17 | 17 |
| Act III | 31 | 23 | 31 | 25 |
| Act IV | 48 | 31 | 57 | 32 |
| Act V | 56 | 34 | 65 | 35 |
| Malthael dead | 86 | 41 | 90 | 42 |

Expect it to fail at times: the layouts change from game to game. Four other runs, between these two,
did not finish by themselves. Their causes are fixed:

- The client crashed early in Act V, with its list of vertex buffers full
  (`patches/X/Client/Gfx/GfxVB.cpp.patch`).
- Beaten by Maghda, the pilot did not go back to her.
- It left the second catapult of Act III during the attack, and that event then never ends.
- It turned back and forth before one cell of the jail in Act I. With that fixed, the same game went
  on to Malthael's death.

In the second run the pilot lost 11 minutes in Act III going back to an old battlefield. That is fixed
too, but no whole run has used the fix yet.

On a Mac, turn Game Mode off. While another game is full screen, macOS keeps the client and the pilot
in its background tier. The game's clock runs on, but the hero walks at half speed and fights many
times slower. `xcrun gamepolicyctl game-mode status` tells whether it is on. A client with a hidden
window can be slowed down too: `SDL_MAC_BACKGROUND_APP=1` keeps it from counting as an app with a
window.

A town portal needs the hero to stand still, and any press starts it over. The pilot first fights
whoever is close, then leaves the hero alone until it opens. A stone portal takes about six real
seconds whatever the clock's speed.

## List the story quests

Create a file named `want-quests` in the observation directory. The game then writes `quests`
there once: every story quest of every act, its steps, the level areas its waypoint belongs to
and what finishes each step (`to <next step> type <objective type> n <parameters> <target>`).
`act` is the number the `W` line of `observe` uses (0 for Act I, 100 for Act II, 200, 300, 400).
The list comes from your own copy of the game. Do not commit it.
