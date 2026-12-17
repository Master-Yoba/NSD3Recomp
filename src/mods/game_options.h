// The Options menu's rows that only the game's thread can read or change, for the F10 overlay
// menu (src/host/overlay_menu.cpp), which runs on the render thread: the game's own Gameplay,
// Video, Sound and Multiplayer settings (its Prefs), "Mods: Controls" (controller buttons,
// src/mods/controls.cpp) and the keys and mouse buttons of "Mods: Keyboard and mouse"
// (src/host/keys.cpp, src/mods/mouse.cpp).
//
// The game's side is in src/mods/options_page.inc: each input update it applies the changes the
// overlay queued and, while the overlay shows one of these pages, writes that page's rows again.
// The overlay reads the latest copy. Plain types only: the overlay can't see the game's headers.
// Builds without the game (the dedicated probe) have none of these functions, so the overlay
// declares them weak.
#pragma once

#include <string>
#include <vector>

namespace D3GameOptions {

enum Page { GAMEPLAY, VIDEO, SOUND, MULTIPLAYER, CONTROLLER, KEYS, PAGES };

struct Row
{
    enum Kind { HEADING, CHECK, CHOICE, BUTTON, NOTE } kind = NOTE;
    int id = 0;            // passed back to D3GameOptionsChange
    std::string label;
    std::string help;      // shown below the list while the row is chosen
    bool on = false;       // CHECK
    int index = 0;         // CHOICE: the chosen value
    std::vector<std::string> values;  // CHOICE
    std::string text;      // BUTTON: what it shows (a key row's keys)
    bool confirm = false;  // BUTTON: asks for a second press first
};

}  // namespace D3GameOptions

// Render thread: the page's latest rows (false until the game has written them once), and that
// the overlay is showing the page, so the game keeps its rows up to date.
bool D3GameOptionsRead(int nPage, std::vector<D3GameOptions::Row> & rows);
void D3GameOptionsWant(int nPage);
// Render thread: a change for the game to make at its next input update. CHECK: 0 or 1;
// CHOICE: the value's index; BUTTON: 1.
void D3GameOptionsChange(int nPage, int nId, int nValue);
