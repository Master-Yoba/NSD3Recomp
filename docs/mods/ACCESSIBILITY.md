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
