// Keyboard remapping inside the host (src/host/keys.cpp), for window.cpp. The game's side
// (the Options page) uses the d3_keys_* functions in window.h.
#pragma once
#include "window.h"

#include <SDL.h>

// Adds what the held keys press to player one's state. down: every scancode, nonzero when
// held. Main thread.
void KeysSample(const Uint8 * down, d3_pad_state & s);
// The zoom keys held (issue #414): 1 zooming in, -1 out, 0 neither or both. Main thread.
int KeysZoom(const Uint8 * down);
// A key went down (not a repeat). True when a key is being chosen on the Options page and
// this key was taken for it, or the choice was cancelled: nothing else should see it. Main
// thread.
bool KeysPressed(SDL_Scancode key);
// A key is being chosen, so the keyboard should not play. Any thread.
bool KeysChoosing();
