# Accessibility

[Mods](../MODS.md) > Accessibility

These rows are on **Mods > Accessibility** in the game. Every mod is off until you switch it on there.
How settings are saved, restarts and `mods.txt`: [How mods work](SETTINGS.md).

Items of the quality-of-life setting `qol` (build option `D3_MOD_QOL`, described on
[Gameplay](GAMEPLAY.md#quality-of-life)) that sit on this page:

- `NoHitFlash` (on the **Mods > Accessibility** page): monsters (and anything else the
  game flashes when it is hit) no longer flash bright for a moment when hit, for players
  sensitive to flashing light (issue #133). The hit still shakes the monster as usual.
  It changes at once.
- **Colour-blind filter** (the `filter_colorblind` setting, also on the **Mods >
  Accessibility** page): the PC game's colour-blind correction (daltonization) for
  protanopia, deuteranopia or tritanopia, which the console builds left out. It works out
  which colours a player with that kind of colour blindness can't tell apart and moves the
  difference into colours they can, over the 3D picture (the HUD keeps its colours). The
  shader is ported from [Blizzard-Shaders](https://github.com/FernandoS27/Blizzard-Shaders)'
  reconstruction of the PC pass (BSD 3-Clause, `src/gfx/vulkan/post/LICENSE-Blizzard-Shaders.txt`)
  with the game's own matrices. `sim_protanopia`, `sim_deuteranopia` and `sim_tritanopia`
  (**Sim Protan**, **Sim Deutan**, **Sim Tritan** on the page) show what such a player
  sees, to check the correction; the game's `sim_protanomaly`, `sim_deuteranomaly`,
  `sim_tritanomaly`, `sim_achromatopsia` and `sim_achromatomaly` can be set with
  `--set filter_colorblind=...` or in a `D3_FILTERS` file. It changes at once.

Options brought over from Diablo IV's accessibility settings:

- **No screen shake** (setting `no_screen_shake`): the camera no longer shakes from blasts,
  quakes and big hits. The game already had this setting (the PC's "disable screen shake")
  but the console menus never showed it. It changes at once.
- **Swap sticks** (setting `swap_sticks`): on every controller the left stick does the right
  stick's job and the other way round, the stick clicks too, for playing with one hand. The
  keyboard's sticks stay as they are. It changes at once.
- **Vibration** (setting `vibration`: `normal`, `light`, `strong` or `off`): the controller
  rumbles where the console game made it rumble (hits, explosions, quakes), at that strength.
  Earlier releases never rumbled. Unset is Normal. Needs a controller SDL can rumble (Xbox,
  PlayStation, Switch Pro and most others). It changes at once.
- **Rumble for every skill** (setting `skill_rumble`, on or off): the game only gives a few
  skills rumble. With this on, every skill on the skill bar gives a short pulse when used and
  another when it hits (issue #530). Longer cooldowns and higher costs feel stronger, and so do
  critical hits and hitting several enemies at once. Light skills used over and over fade to
  about half until you pause for a second or two. The game's own rumble stays, and Vibration sets the strength of
  both (Off turns both off). Damage over time isn't felt, and pets' hits only while you are
  using skills yourself. `src/mods/skill_rumble.inc`. It changes at once.
- **Sticky target lock** (setting `sticky_target_lock`): the Target lock button (on L in the
  Switch layout, L2 in the PlayStation/Xbox one; [Controls](CONTROLS.md) moves it) locks on
  with one press and lets go with the next, instead of only while it is held. The lock still
  ends when the target dies. It changes at once.
- **Pointer size** (setting `cursor_size`: `normal`, `large` or `huge`): the mouse pointer
  is drawn two or three times as big. It changes at once.
- **Reduce strobing** (setting `reduce_strobing`): sudden jumps in how bright the whole 3D
  picture is (lightning, big blasts, screen-wide flashes) are held back: a frame may be at most
  about a tenth brighter than the last moments were, and a lasting change (walking into a
  bright place) fades in over a second or two instead. Small bright things, the HUD, menus and
  the game's videos are left alone. Vulkan (`src/gfx/vulkan/post/strobe.frag`) and Metal.
  Costs about 0.05 ms a frame. It changes at once.
- **Toggle channelled skills** (setting `channel_toggle`): skills that keep going while their
  button is held (Whirlwind, Strafe, Disintegrate, Firebats, Siphon Blood, Arcane Torrent,
  Rapid Fire, Ray of Frost and the rest) start with one press of their button and stop with
  the next, so the button needn't be held. Works for the controller and for keys bound to
  pad buttons. Opening a menu, pausing, a cutscene, death or leaving the game lets go.
  `src/mods/channel_toggle.inc`. It changes at once.
- **Loot ping** (setting `loot_ping`: `off`, `legendary`, `rare` or `magic`): every two seconds
  the best item lying on screen of that quality or better (set items count as legendary) plays
  its drop sound again from where it lies, so it can be found by ear; with headphones the sound
  says which side it is on. The game already plays each item's drop sound once as it lands.
  It changes at once.
- **Subtitle size, colour and background** (settings `subtitle_size`: `normal`, `large` (1.3x)
  or `huge` (1.6x); `subtitle_color`: `white` or `yellow`; `subtitle_background`: on or off):
  film subtitles are drawn larger, in yellow and over a dark box. The quest dialogue shown over
  speakers' heads (Options > Video > Quest subtitles) follows the colour; its font has no bigger
  sizes, so it keeps its size. Subtitles
  themselves are turned on in Options > Video. It changes at once.
- **Enemy outline colour** (setting `outline_color`: `default` red, `yellow`, `cyan`, `magenta`
  or `white`): the outline round the targeted enemy is drawn in that colour instead of red.
  Friendly outlines (NPCs, items) keep the game's colour. It changes at once.
- **Hero outline** (setting `hero_outline`: `off`, `white`, `cyan` or `gold`): each local
  player's own hero is outlined all the time in that colour, so it stays easy to find among
  effects and monsters. Uses the same outline the game draws round targets. It changes at once.
- **Objective ping** (setting `objective_ping`, on or off): every three seconds a chime plays
  20 units from the hero in the direction of the current objective, every 1.5 seconds within
  30 units, and stops once the hero reaches it. It points at the minimap's objective marker
  when there is one, else at the nearest quest target or quest giver the minimap knows (bounty
  targets, NPCs with something to say), else at a quest map marker. Vendors and waypoints are
  left out. With headphones the sound says which side to go. It changes at once.
- **Text size** (setting `text_size`: `0` normal, `2` larger, `4` largest; also on Options >
  Video; at the next start): menu and HUD text is drawn bigger. A label with no room for the
  bigger size (too wide for a one-line label, too tall for wrapped text) is stepped back down
  until it fits, never below its usual size, so labels no longer run out of their boxes. Long
  texts that scroll, such as skill descriptions, stay big and scroll further.
