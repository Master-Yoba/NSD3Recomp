// Map overlay (setting map_overlay, issue 293): a see-through map over the middle of the
// screen that stays up while the hero moves and fights, like the PC game's Tab map.
//
// The console's own map (D-pad, UIMap.cpp) opens as a screen set, which stops the hero, so it
// can't be used for this. The HUD's corner minimap (UIMinimap, X/Client/UserInterface/
// Interface/UIMinimap.cpp) is a plain HUD control and already has what an overlay needs: an
// alpha that fades its map tiles and markers (m_bAlpha), the square mask the full map uses,
// and a zoom. DecompSources.cmake patches UIMinimap::Draw so that, while the overlay is up,
// the corner minimap draws its map once more in the rectangle given here, with the
// transparency and zoom chosen in Mods: User Interface > Map Overlay, and then puts its own
// size and look back. The tiles are drawn as scaled pieces, so a big rectangle stays sharp.
//
// M on the keyboard (src/host/window.cpp, unless a key row uses M) or the chosen stick click
// on a controller (setting map_overlay_button) shows and hides it.
#include <stdio.h>

extern "C" int d3_hotkeys_take_mask(int mask);  // src/host/window.h

namespace {

const int kHotkeyMapOverlay = 1 << 9;  // src/host/window.h's D3_HOTKEY_MAP_OVERLAY

// The game's UI is laid out in a 960 x 720 box (UIUtils.cpp's SetUICConversionConstansts),
// centred on the screen; wider screens add room left and right of it.
const float kUICWidth = 960.0f;
const float kUICHeight = 720.0f;

bool sgbShown;

}  // namespace

// Called from UIMinimap::Draw for the HUD minimap, once a frame while the HUD is drawn.
// Returns 1 when the overlay is up, with arParams = alpha (0 to 1), zoom (the minimap's scale
// is 1; 2 shows twice as far), and the rectangle's left, top, right, bottom in UI units.
int D3ModMapOverlayParams(float * arParams)
{
    const int nKeys = d3_hotkeys_take_mask(kHotkeyMapOverlay);
    if (!d3_mod_on("map_overlay"))
    {
        sgbShown = false;
        return 0;
    }
    if (nKeys)
    {
        sgbShown = !sgbShown;
        fprintf(stderr, "map_overlay: %s\n", sgbShown ? "shown" : "hidden");
    }
    if (!sgbShown)
    {
        return 0;
    }

    int nAlpha = d3_mod_int("map_overlay_alpha", 60);  // percent opaque
    nAlpha = nAlpha < 10 ? 10 : nAlpha > 100 ? 100 : nAlpha;
    float flZoom = d3_mod_float("map_overlay_zoom", 1.5f);
    flZoom = flZoom < 0.5f ? 0.5f : flZoom > 4.0f ? 4.0f : flZoom;
    int nSize = d3_mod_int("map_overlay_size", 80);  // percent of the screen's height
    nSize = nSize < 30 ? 30 : nSize > 100 ? 100 : nSize;

    // Centred on the screen, where the hero stands. 1.4 times as wide as high fits a 16:9
    // screen at the largest size without reaching its edges.
    const float flHeight = kUICHeight * nSize / 100.0f;
    const float flWidth = flHeight * 1.4f;
    arParams[0] = nAlpha / 100.0f;
    arParams[1] = flZoom;
    arParams[2] = kUICWidth * 0.5f - flWidth * 0.5f;
    arParams[3] = kUICHeight * 0.5f - flHeight * 0.5f;
    arParams[4] = kUICWidth * 0.5f + flWidth * 0.5f;
    arParams[5] = kUICHeight * 0.5f + flHeight * 0.5f;
    return 1;
}
