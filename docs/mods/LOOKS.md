# Looks

[Mods](../MODS.md) > Looks

These rows are on **Mods > Looks** in the game. Every mod is off until you switch it on there.
How settings are saved, restarts and `mods.txt`: [How mods work](SETTINGS.md).

**Looks**: the picture filters (colour looks, vignette, film grain and the rest), which the
Metal and Vulkan renderers draw, and the Darkening of Tristram look, which every renderer
has. Rows a renderer can't draw are left out.
Also **Hide buff transformations**.

- Picture filters, switched while the game runs from Mods > Looks (the
  `filter_*` settings; see `src/mods/filters.cpp`). Colour looks
  (vivid, gritty, noir, sepia, warm, cold, bleach bypass), vignette, film grain, colour
  fringing, scanlines, pixel art, tilt-shift, and three that read the depth buffer:
  ambient occlusion (worked out by the renderer itself, since the game's own SSAO never
  reaches the Switch's materials; its row is on the Video page), distance fog and outlines.
  The Vulkan renderer draws them with the same shaders as the Metal one
  (`src/gfx/vulkan/post/`). They are drawn once
  the 3D picture is finished and before the HUD, so menus and text are left alone.
  `retro` puts every area in the Darkening of Tristram's Diablo 1 look (the 2017
  anniversary event's filter: every area is given that dungeon's weather, whose colour
  grade, lights and retro switch make the look), and
  `upscale` scales the picture to the window with Apple's MetalFX spatial upscaler when
  the window is larger. Starting the game with `D3_FILTERS=<file>` reads another file;
  `D3_FILTER_DEBUG=ao` or `depth` shows the ambient occlusion or the distances alone.
- **Darkening of Tristram look off** (setting `darkening_off`, on the Looks page; issue 379):
  the anniversary dungeon itself is drawn in the normal look: no dithering, full animation,
  normal lights, fonts and damage numbers. While the event runs, New Tristram keeps its own
  music instead of the Diablo 1 town theme. The dungeon's monsters, layout and rewards are
  unchanged. With the `retro` filter on as well, the filter wins. It changes at once.
  `src/mods/filters.cpp` (`D3ModRetroSwitch`), through `X/Client/CWorld.cpp`.
- **Hide buff transformations** (setting `hide_buff_looks`, on the Looks page, issue 360):
  Wrath of the Berserker, Akarat's Champion, Vengeance, Epiphany and Archon no longer change how
  a hero looks, so their gear and transmog show for as long as the buff lasts. The buff's power,
  its effects around the hero and every other look change (a dead hero's ghost, for one) are
  the game's. Each player chooses for themselves how every hero looks on their screen; a change
  shows from the next time a buff starts. `src/mods/buff_looks.cpp`.
