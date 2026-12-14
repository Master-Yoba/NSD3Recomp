// Map overlay (setting map_overlay, issue 293): a see-through map over the screen that stays
// up while the hero moves and fights, like the PC game's Tab map.
//
// The console's own map (D-pad, UIMap.cpp) opens as a screen set, which stops the hero, so it
// can't be used for this. The HUD's corner minimap (UIMinimap, X/Client/UserInterface/
// Interface/UIMinimap.cpp) is a plain HUD control and already has what an overlay needs: an
// alpha that fades its map tiles and markers (m_bAlpha) and a zoom. DecompSources.cmake
// patches UIMinimap::Draw so that, while the overlay is up, the corner minimap draws its map
// once more in the oval given here, centred on the hero, with the transparency and
// magnification chosen in Mods: User Interface > Map Overlay, and then puts its own size and
// look back. The tiles are drawn as scaled pieces, so a big oval stays sharp.
//
// M on the keyboard (src/host/window.cpp, unless a key row uses M) or the chosen stick click
// on a controller (setting map_overlay_button) shows and hides it, only while the game is
// being played: in a menu, the stick click goes to the game as before (L3 is Unequip in the
// inventory, R3 Junk), and M does nothing.
#include <atomic>
#include <stdio.h>
#include <time.h>

extern "C" int d3_hotkeys_take_mask(int mask);  // src/host/window.h
float D3ModCameraDistanceApplied();             // src/mods/camera_zoom.cpp

namespace {

const int kHotkeyMapOverlay = 1 << 9;  // src/host/window.h's D3_HOTKEY_MAP_OVERLAY

// The game's UI is laid out in a 960 x 720 box (UIUtils.cpp's SetUICConversionConstansts),
// centred on the screen; wider screens add room left and right of it.
const float kUICWidth = 960.0f;
const float kUICHeight = 720.0f;
const float kWide = 1.5f;  // the oval's width over its height

bool sgbShown;
std::atomic<long long> sgnLastDrawnMs{0};  // when the HUD minimap last drew, for the input thread

long long sNowMs()
{
    timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long long)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

}  // namespace

// For src/host/window.cpp's input thread: 1 while a game is being played with the HUD up (the
// HUD minimap drew in the last quarter second), so M and the chosen stick click toggle the
// overlay. In menus the HUD is not drawn, and the click is left to the game.
extern "C" int d3_map_overlay_in_play(void)
{
    return d3_mod_on("map_overlay") && sNowMs() - sgnLastDrawnMs.load() < 250;
}

// The same without the mod: 1 while a game is being played with the HUD up. The camera zoom's
// controller hold and mouse wheel (issue #414, src/host/window.cpp) act only then.
extern "C" int d3_hud_in_play(void)
{
    return sNowMs() - sgnLastDrawnMs.load() < 250;
}

// Called from UIMinimap::Draw for the HUD minimap, once a frame while the HUD is drawn.
// Returns 1 when the overlay is up, with arParams = alpha (0 to 1), the factor for the
// minimap's zoom (below 1 shows things bigger), and the oval's left, top, right, bottom in UI
// units, centred on the screen (the patch moves it onto the hero).
int D3ModMapOverlayParams(float * arParams)
{
    sgnLastDrawnMs.store(sNowMs());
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
    // How many times bigger than on the corner minimap things are drawn. About 24 lines the
    // map up with the world at the game's camera distance (measured on the test PC: the
    // waypoint and follower markers sit on them); the Camera distance mod moves the camera
    // back by its factor (and the zoom by its own), so the world looks that much smaller and the map follows it.
    float flMagnify = d3_mod_float("map_overlay_zoom", 24.0f);
    flMagnify = flMagnify < 1.0f ? 1.0f : flMagnify > 40.0f ? 40.0f : flMagnify;
    const float flCamera = D3ModCameraDistanceApplied();  // with the zoom (issue #414)
    if (flCamera >= 0.25f && flCamera <= 4.0f)
    {
        flMagnify /= flCamera;
    }
    // The oval's height, in percent of the screen's. Past 100 its soft edge leaves the
    // screen, so the map reaches the edges and only the corners fade.
    int nSize = d3_mod_int("map_overlay_size", 80);
    nSize = nSize < 30 ? 30 : nSize > 160 ? 160 : nSize;

    const float flHeight = kUICHeight * nSize / 100.0f;
    const float flWidth = flHeight * kWide;
    arParams[0] = nAlpha / 100.0f;
    arParams[1] = 1.0f / flMagnify;
    arParams[2] = kUICWidth * 0.5f - flWidth * 0.5f;
    arParams[3] = kUICHeight * 0.5f - flHeight * 0.5f;
    arParams[4] = kUICWidth * 0.5f + flWidth * 0.5f;
    arParams[5] = kUICHeight * 0.5f + flHeight * 0.5f;
    return 1;
}
