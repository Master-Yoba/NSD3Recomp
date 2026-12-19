// The overlay menu's font: ImGui's own, with system fonts for the letters it lacks.
#pragma once

// Adds it to the current ImGui context; false when no system font was found (ImGui's is still there).
bool D3OverlayFonts();

// Before each ImGui frame: adds a font for the Chinese, Japanese or Korean letters the last frame
// wanted and no font had. `language` is the game's text language (its code, as jpJP; may be null).
void D3OverlayFontsUpdate(const char * language);
