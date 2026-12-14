// PC-style controls and HUD (setting pc_controls, issue #116): the keyboard and mouse play as on
// the PC game, and the HUD names the keys.
//
// The console game has no PC action bar, PC HUD or PC key pictures (they were taken out of the
// console build), so this works with the console's own pieces:
//
//   keys    1 to 4 use the skills the game's controller screen calls Skill 2 to Skill 5, Q the
//           potion, T Town Portal, Left Shift target lock, I or C the inventory, Tab or M the map,
//           and Escape opens the game menu while playing and goes back in menus. The host's
//           keyboard (src/host/keys.cpp, kPcKeys) asks d3_pc_pad below which pad button each
//           presses: Mods: Controls can move the potion, portal, lock and skills to other
//           buttons, and the keys follow.
//   mouse   left button: walks to the pointer, or, with an enemy under the pointer, turns to it
//           and uses the primary skill (Skill 1); with a person, object or item under it, walks
//           there and talks to it, opens it or picks it up. Right button: Skill 6. Clicks on
//           menus still click them (src/mods/mouse.cpp, binds "attack" and "skill6").
//   HUD     while the keyboard or mouse was used last (d3_input_last_keyboard), the skill bar,
//           the potion and the skills screen show the key or mouse button instead of the
//           controller's: 1 2 3 4, LMB and RMB, Q. A controller press brings its buttons back.
//           The game's skill-bar labels (UIConsoleHUD.cpp, UISkillsConsole.cpp) go through
//           D3ModSkillIconName (src/mods/controller_icons.cpp), which asks D3ModPcKeyLabel.
//   layout  with those names showing and one local player, the skill bar is laid out as on the
//           PC: the six skills in the PC's order, 1 2 3 4 LMB RMB, and the whole HUD (globe,
//           bars, potion, skills, buffs) moved to the middle of the bottom of the screen
//           (D3ModPcLayoutHUD, called by the console HUD's skill update). A controller press
//           puts the console's layout back.
//
// D3ModPcControlsUpdate runs once per input update on the UI thread (InputNX64.cpp's patch, next
// to the Mouse mod) and works out, for the host's input thread, whether the hero is being played
// and which pad button each action is on.
#include "X/Client/UserInterface/Controls/UITextControl.h"
#include "X/Client/UserInterface/Controls/UIWindowControl.h"
#include "X/Client/UserInterface/Interface/UIGame.h"
#include "X/Client/UserInterface/UI.h"
#include "X/Client/UserInterface/UIID.h"
#include "X/Client/CPlayer.h"
#include "X/Common/Player.h"
#include "X/Sigma/RefString.h"

#include <atomic>
#include <stdio.h>
#include <string.h>
#include <strings.h>

extern "C" int d3_input_last_keyboard(void);                    // src/host/window.h
extern "C" int d3_keys_text(int row, char * out, int size);     // src/host/window.h
int D3ModControlsButton(int nController, int nWhat, int nDefault);  // src/mods/controls.cpp
const char * D3ModMouseBindWord(int nButton);                   // src/mods/mouse.cpp
namespace UIMap { BOOL IsOpen(); }                              // X/Client/UserInterface/Interface/UIMap.cpp

namespace {

// The actions, as src/host/keys.cpp numbers them (PC_*), then the mouse's.
enum {
    PC_SKILL2, PC_SKILL3, PC_SKILL4, PC_SKILL5, PC_POTION, PC_PORTAL, PC_LOCK, PC_INVENTORY, PC_MAP, PC_MENU,
    PC_SKILL6, PC_PRIMARY, kActions
};

// src/host/window.h's pad buttons.
enum {
    PAD_A = 0, PAD_B, PAD_X, PAD_Y, PAD_STICK_L, PAD_STICK_R, PAD_L, PAD_R, PAD_ZL, PAD_ZR, PAD_PLUS, PAD_MINUS,
    PAD_LEFT, PAD_UP, PAD_RIGHT, PAD_DOWN
};

// The game's InputButton numbers (named the Xbox way: 0 bottom, 1 right, 2 left, 3 top, 4 to 7
// the shoulders, 11 the d-pad's right) as the host's pad buttons, which are named the Switch's
// way (its X is on top).
int PadOfGameButton(int nButton)
{
    static const int kPad[12] = {PAD_A, PAD_B, PAD_Y, PAD_X, PAD_L, PAD_R, PAD_ZL, PAD_ZR, -1, -1, -1, PAD_RIGHT};
    return nButton >= 0 && nButton < 12 ? kPad[nButton] : -1;
}

std::atomic<int> sgnPads[kActions];
std::atomic<bool> sgbInGame{false};  // a hero is in a game
std::atomic<bool> sgbPlaying{false};  // ... and no menu or dialog is open
std::atomic<bool> sgbReady{false};

// The skill bar's slots for Skill 2 to Skill 6 (ControllerSchemeDefinition's SkillSlotBindings,
// as src/mods/controls.cpp numbers them).
const int kSkillSlot[5] = {4, 3, 2, 5, 1};

void ReadPads()
{
    for (int i = 0; i < 4; i++)
    {
        sgnPads[PC_SKILL2 + i] = PadOfGameButton(D3ModControlsButton(-1, 10 + kSkillSlot[i], -1));
    }
    sgnPads[PC_SKILL6] = PadOfGameButton(D3ModControlsButton(-1, 10 + kSkillSlot[4], -1));
    sgnPads[PC_POTION] = PadOfGameButton(D3ModControlsButton(-1, 0, 5));
    sgnPads[PC_LOCK] = PadOfGameButton(D3ModControlsButton(-1, 1, 4));
    sgnPads[PC_PORTAL] = PadOfGameButton(D3ModControlsButton(-1, 2, 11));
    sgnPads[PC_PRIMARY] = PAD_A;
    sgnPads[PC_INVENTORY] = PAD_PLUS;
    sgnPads[PC_MAP] = PAD_DOWN;
    sgnPads[PC_MENU] = PAD_MINUS;
    sgbReady = true;
}

// The key a PC key action has, as the HUD shows it.
const char * const kActionKey[kActions] = {"1", "2", "3", "4", "Q", "T", "Shift", "I", "Tab", "Esc", NULL, NULL};

bool On()
{
    return d3_mod_on("pc_controls") != 0;
}

}  // namespace

void D3ModPcControlsUpdate()
{
    if (!On())
    {
        return;
    }
    static unsigned s_nGeneration = ~0u;
    if (s_nGeneration != d3_mod_generation() || !sgbReady)
    {
        ReadPads();
        s_nGeneration = d3_mod_generation();
    }
    const bool bInGame = PlayerGetFirstInGame() != NULL;
    sgbInGame = bInGame;
    // The map is a screen of its own, not a menu to the game: Tab and Escape close it.
    sgbPlaying = bInGame && !UIGame::MenuIsActive() && !UIGame::ModalIsActive() && !UIMap::IsOpen();
}

// For src/host/keys.cpp, on the input thread: the pad button (D3_PAD_*) a PC key's action
// presses now, or -1 for none. While the hero is played, each presses its own button; in a menu
// Escape (and, during a game, the inventory and map keys) go back, the rest do nothing.
extern "C" int d3_pc_pad(int nAction)
{
    if (!On() || nAction < 0 || nAction >= kActions || !sgbReady)
    {
        return -1;
    }
    if (sgbPlaying)
    {
        return sgnPads[nAction];
    }
    if (nAction == PC_MENU || (sgbInGame && (nAction == PC_INVENTORY || nAction == PC_MAP)))
    {
        return PAD_B;
    }
    return -1;
}

// For src/mods/mouse.cpp: the pad button of the primary skill or Skill 6, or -1.
int D3ModPcMousePad(bool bSkill6)
{
    if (!sgbReady)
    {
        ReadPads();
    }
    return sgnPads[bSkill6 ? PC_SKILL6 : PC_PRIMARY];
}

bool D3ModPcControlsOn()
{
    return On();
}

// For D3ModSkillIconName (src/mods/controller_icons.cpp): with PC-style controls on and the
// keyboard or mouse used last, the text the skill bar shows for a binding the game names as
// a picture ("{icon:button3}", "{icon:r1}"): the key or mouse button that presses it. False
// leaves the picture.
bool D3ModPcKeyLabel(const char * szIcon, CRefString & sLabel)
{
    if (!szIcon || !On() || !d3_input_last_keyboard())
    {
        return false;
    }
    // The game's picture names, named the Xbox way, as its InputButton numbers.
    static const struct { const char * szName; int nButton; } kIcons[] = {
        {"button1", 0}, {"button2", 1}, {"button3", 2}, {"button4", 3},
        {"l1", 4}, {"r1", 5}, {"l2", 6}, {"r2", 7}, {"right", 11},
    };
    const char * szName = strstr(szIcon, "{icon:");
    if (!szName)
    {
        return false;
    }
    szName += 6;
    const size_t nLength = strcspn(szName, ",}");
    int nPad = -1;
    for (const auto & t : kIcons)
    {
        if (strlen(t.szName) == nLength && strncasecmp(szName, t.szName, nLength) == 0)
        {
            nPad = PadOfGameButton(t.nButton);
        }
    }
    if (nPad < 0)
    {
        return false;
    }
    if (!sgbReady)
    {
        ReadPads();
    }
    // A mouse button first (the primary skill and Skill 6 are the mouse's on the PC), then the
    // PC keys, then a key the player gave that button's row on Mods: Keyboard and Mouse.
    static const char * const kMouse[5] = {"LMB", "MMB", "RMB", "M4", "M5"};
    for (int m = 0; m < 5; m++)
    {
        const char * szBind = D3ModMouseBindWord(m);
        const bool bAttack = strcmp(szBind, "attack") == 0, bSkill6 = strcmp(szBind, "skill6") == 0;
        if ((bAttack && nPad == sgnPads[PC_PRIMARY]) || (bSkill6 && nPad == sgnPads[PC_SKILL6]))
        {
            sLabel = kMouse[m];
            return true;
        }
    }
    for (int a = 0; a < kActions; a++)
    {
        if (kActionKey[a] && sgnPads[a] == nPad)
        {
            sLabel = kActionKey[a];
            return true;
        }
    }
    // src/host/keys.cpp's rows for the face buttons, shoulders and the d-pad's right.
    static const int kRowOfPad[16] = {8, 9, 10, 11, -1, -1, 12, 13, 14, 15, 16, 17, 20, 18, 21, 19};
    char szKeys[64];
    if (nPad < 16 && kRowOfPad[nPad] >= 0 && d3_keys_text(kRowOfPad[nPad], szKeys, sizeof szKeys) > 0)
    {
        szKeys[strcspn(szKeys, ",")] = 0;
        sLabel = szKeys;
        return true;
    }
    return false;
}

// The skill bar's and skills screen's binding text is sized for a button picture. Before a key's
// name is set there (szText not a picture), the font is made to fit the box: one character
// fills most of its height, LMB a little under half. A picture puts the game's size back.
void D3ModPcFitLabel(UIText & tText, const char * szText)
{
    if (tText.m_nFontSizeOriginal <= 0)
    {
        return;
    }
    if (!szText || szText[0] == '{' || !szText[0])
    {
        tText.SetFontSize(tText.m_nFontSizeOriginal);
        return;
    }
    const float flHeight = tText.GetWindowRect().bottom - tText.GetWindowRect().top;
    const size_t nLength = strlen(szText);
    const float flShare = nLength <= 1 ? 0.75f : nLength == 2 ? 0.6f : 0.45f;
    int32 nSize = (int32)(flHeight * flShare);
    nSize = nSize < 8 ? 8 : nSize > tText.m_nFontSizeOriginal ? tText.m_nFontSizeOriginal : nSize;
    tText.SetFontSize(nSize);
}

namespace {

// What the PC layout has moved, so it can be put back: by how much, in UI units.
struct Moved
{
    UIID id;
    Vector2D vecBy;
};
Moved sgtMain = {GetUIIDNone(), Vector2D(0.0f, 0.0f)};
Moved sgarSlots[6] = {
    {GetUIIDNone(), Vector2D(0.0f, 0.0f)}, {GetUIIDNone(), Vector2D(0.0f, 0.0f)}, {GetUIIDNone(), Vector2D(0.0f, 0.0f)},
    {GetUIIDNone(), Vector2D(0.0f, 0.0f)}, {GetUIIDNone(), Vector2D(0.0f, 0.0f)}, {GetUIIDNone(), Vector2D(0.0f, 0.0f)},
};

// Moves a window so it is vecBy from where the game put it.
void MoveBy(Moved & t, const UIID & id, const Vector2D & vecBy)
{
    if (!(t.id == id))
    {
        t.id = id;  // a new HUD: the game laid it out afresh
        t.vecBy = Vector2D(0.0f, 0.0f);
    }
    if (!UI_TestID(id))
    {
        return;
    }
    const Vector2D vecDelta(vecBy.x - t.vecBy.x, vecBy.y - t.vecBy.y);
    UI_GetWindowFromID(id).Move(vecDelta);
    t.vecBy = vecBy;
}

// A slot's place in the PC's order by its key name, or -1.
int PcRank(const UIID & idSlot)
{
    static const char * const kOrder[6] = {"1", "2", "3", "4", "LMB", "RMB"};
    const UIID idBinding = UIIDCreateFromParent(idSlot, ".KeyBinding");
    if (!UI_TestID(idBinding))
    {
        return -1;
    }
    const char * szText = UI_GetTextFromID(idBinding).GetText().GetText();
    for (int i = 0; szText && i < 6; i++)
    {
        if (strcmp(szText, kOrder[i]) == 0)
        {
            return i;
        }
    }
    return -1;
}

}  // namespace

// From the console HUD's skill update (UIConsoleHUD.cpp's UpdateSkills), each frame for a local
// player's HUD: idMain its frame, arSlots its six skill slots.
void D3ModPcLayoutHUD(const UIID & idMain, const UIID * arSlots)
{
    // The single-player frame only: in local co-op each player has a corner.
    const bool bPc = On() && d3_input_last_keyboard() && PlayerGetLocalPlayerCount() <= 1;
    // The slots' places as the game laid them out, left to right.
    float arX[6], arY[6];
    int arRank[6];
    bool bAll = true;
    for (int i = 0; i < 6; i++)
    {
        const bool bSame = sgarSlots[i].id == arSlots[i];
        if (!UI_TestID(arSlots[i]))
        {
            bAll = false;
            arX[i] = arY[i] = 0.0f;
            arRank[i] = -1;
            continue;
        }
        const Rect2D & r = UI_GetWindowFromID(arSlots[i]).GetWindowRect();
        arX[i] = r.left - (bSame ? sgarSlots[i].vecBy.x : 0.0f);
        arY[i] = r.top - (bSame ? sgarSlots[i].vecBy.y : 0.0f);
        arRank[i] = bPc ? PcRank(arSlots[i]) : -1;
    }
    // The places sorted left to right, and the slots by rank (unranked ones after, as they were).
    int arPlace[6] = {0, 1, 2, 3, 4, 5};
    for (int a = 0; a < 6; a++)
    {
        for (int b = a + 1; b < 6; b++)
        {
            if (arX[arPlace[b]] < arX[arPlace[a]])
            {
                const int t = arPlace[a];
                arPlace[a] = arPlace[b];
                arPlace[b] = t;
            }
        }
    }
    int arSlot[6] = {0, 1, 2, 3, 4, 5};
    for (int a = 0; a < 6; a++)
    {
        for (int b = a + 1; b < 6; b++)
        {
            const int ra = arRank[arSlot[a]] < 0 ? 6 + arSlot[a] : arRank[arSlot[a]];
            const int rb = arRank[arSlot[b]] < 0 ? 6 + arSlot[b] : arRank[arSlot[b]];
            if (rb < ra)
            {
                const int t = arSlot[a];
                arSlot[a] = arSlot[b];
                arSlot[b] = t;
            }
        }
    }
    float flLeft = 1e9f, flRight = -1e9f;
    for (int k = 0; k < 6; k++)
    {
        const int i = arSlot[k], p = arPlace[k];
        const Vector2D vecBy = bPc && bAll ? Vector2D(arX[p] - arX[i], arY[p] - arY[i]) : Vector2D(0.0f, 0.0f);
        MoveBy(sgarSlots[i], arSlots[i], vecBy);
        if (UI_TestID(arSlots[i]))
        {
            const Rect2D & r = UI_GetWindowFromID(arSlots[i]).GetWindowRect();
            flLeft = r.left - sgarSlots[i].vecBy.x < flLeft ? r.left - sgarSlots[i].vecBy.x : flLeft;
            flRight = r.right - sgarSlots[i].vecBy.x > flRight ? r.right - sgarSlots[i].vecBy.x : flRight;
        }
    }
    // The frame: the skill row's middle to the middle of the screen (the UI is 960 units wide,
    // centred). Only sideways; the game keeps it on the bottom edge.
    float flShift = 0.0f;
    if (bPc && bAll && UI_TestID(idMain) && flRight > flLeft)
    {
        const float flMainBy = sgtMain.id == idMain ? sgtMain.vecBy.x : 0.0f;
        flShift = 480.0f - ((flLeft + flRight) * 0.5f - flMainBy);
    }
    MoveBy(sgtMain, idMain, Vector2D(flShift, 0.0f));
}
