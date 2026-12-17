// PC-style controls and HUD (setting pc_controls, issue #116): the keyboard and mouse play as on
// the PC game, and the HUD names the keys.
//
// The console game has no PC action bar, PC HUD or PC key pictures (they were taken out of the
// console build), so this works with the console's own pieces:
//
//   keys    1 to 4 use the skills the game's controller screen calls Skill 2 to Skill 5, Q the
//           potion, T Town Portal, Left Shift target lock, I or C the inventory, Tab or M the map,
//           and Escape opens the game menu while playing, skips a conversation and goes back in
//           menus. The host's
//           keyboard (src/host/keys.cpp, kPcKeys) asks d3_pc_pad below which pad button each
//           presses: Mods: Controls can move the potion, portal, lock and skills to other
//           buttons, and the keys follow.
//           While a menu is open, more keys press the controller's other buttons, and the
//           prompts name them: Q and E the shoulders (the tabs at a screen's top), C the left
//           face button (Character Details), F the top one, Z and X the triggers, U and J the
//           stick presses, Backspace Minus.
//   mouse   left button: walks to the pointer, or, with an enemy under the pointer, turns to it
//           and uses the primary skill (Skill 1); with a person, object or item under it, walks
//           there and talks to it, opens it or picks it up. Right button: Skill 6. Clicks on
//           menus still click them (src/mods/mouse.cpp, binds "attack" and "skill6"). In a
//           conversation a left click goes to the next line. Skills aim at the pointer: with no
//           enemy to take they go toward it (ground skills land on it) and the hero turns to
//           face it (ControllerUtils.cpp's and ConsoleTargeting.cpp's patches).
//   HUD     the skill bar, the potion and the skills screen show the key or mouse button instead
//           of the controller's: 1 2 3 4, LMB and RMB, Q. The mod is for playing with the
//           keyboard and mouse, so this stays while it is on, whatever a controller does.
//           The game's skill-bar labels (UIConsoleHUD.cpp, UISkillsConsole.cpp) go through
//           D3ModSkillIconName (src/mods/controller_icons.cpp), which asks D3ModPcKeyLabel.
//   order   with one local player, the skill bar's six slots show
//           the skills in the PC's order, 1 2 3 4 LMB RMB, left to right (D3ModPcSkillOrder:
//           the HUD's slots are told which button's skill to show, so icons, cooldowns and
//           names all follow). Turning the mod off puts the console's order back.
//
// D3ModPcControlsUpdate runs once per input update on the UI thread (InputNX64.cpp's patch, next
// to the Mouse mod) and works out, for the host's input thread, whether the hero is being played
// and which pad button each action is on.
#include "X/Client/UserInterface/Controls/UITextControl.h"
#include "X/Client/UserInterface/Interface/UIGame.h"
#include "X/Client/CPlayer.h"
#include "X/Client/CGame.h"
#include "X/Common/Player.h"
#include "X/Sigma/RefString.h"

#include <atomic>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <strings.h>
#include <unordered_map>

extern "C" int d3_keys_text(int row, char * out, int size);     // src/host/window.h
extern "C" int d3_keys_menu_text(int pad, char * out, int size);  // src/host/window.h
int D3ModControlsButton(int nController, int nWhat, int nDefault);  // src/mods/controls.cpp
const char * D3ModMouseBindWord(int nButton);                   // src/mods/mouse.cpp
bool D3ModIconsHaveMouse();                                     // src/mods/controller_icons.cpp
void D3ModMouseSkillPressed();                                  // src/mods/mouse.cpp
namespace UIMap { BOOL IsOpen(); }                              // X/Client/UserInterface/Interface/UIMap.cpp
namespace Console { namespace Screens {                         // X/Client/UserInterface/Console/ConsoleScreenManager.cpp
BOOL IsScreenManagerValid(); BOOL IsScreenSetOpen(); BOOL IsModalDialogVisible(); void UpdateButtonLegendText(); } }
namespace UINPC { namespace Console { BOOL InteractMenuIsActive(); } }  // UIConsoleNPC.cpp
namespace UIConversation {                                      // X/Client/UserInterface/Interface/UIConversations.cpp
BOOL CanCancel(); BOOL IsSkipAllButtonOnCooldown(); void ConsoleCancel(const UIID & id, const int32 nControllerIndex); }
namespace Controller {                                          // X/Client/Definitions/ControllerSchemeDefinition.cpp
int32 GetButtonFromSlot(int32 nSlot, const Player * ptPlayer); int32 GetPotionButton(const Player * ptPlayer); }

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
std::atomic<bool> sgbTalking{false};  // a conversation's dialog is up (and can be skipped)
std::atomic<bool> sgbSkipTalk{false};  // Escape asked to skip it, for the UI thread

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

// True while one of the console game's screens is up over the world: the inventory, a vendor
// or artisan, the stash, the pause menu, a dialog or an NPC's talk menu (UIGame::MenuIsActive is
// the PC's and always false in the console build). For this file and src/mods/mouse.cpp.
bool D3ModGameScreenOpen()
{
    const bool bValid = Console::Screens::IsScreenManagerValid() != FALSE;
    const int nWhy = (UIGame::MenuIsActive() ? 1 : 0) | (UIGame::ModalIsActive() ? 2 : 0) |
                     (bValid && Console::Screens::IsScreenSetOpen() ? 4 : 0) |
                     (bValid && Console::Screens::IsModalDialogVisible() ? 8 : 0) |
                     // The talk menu's window only exists in a game (the title screen fails the game's check).
                     (PlayerGetFirstInGame() != NULL && UINPC::Console::InteractMenuIsActive() ? 16 : 0);
    // D3_MOUSE_TRACE: which of them changed (1 menu, 2 modal, 4 screen set, 8 dialog, 16 talk).
    static const bool s_bTrace = getenv("D3_MOUSE_TRACE") != NULL;
    static int s_nLastWhy = -1;
    if (s_bTrace && nWhy != s_nLastWhy)
    {
        fprintf(stderr, "pc: screen open %d\n", nWhy);
        s_nLastWhy = nWhy;
    }
    return nWhy != 0;
}

void D3ModPcControlsUpdate()
{
    // The console button legend names keys while the mod is on: redraw it when that changes.
    static bool s_bWasOn = false;
    if (On() != s_bWasOn)
    {
        s_bWasOn = On();
        if (Console::Screens::IsScreenManagerValid())
        {
            Console::Screens::UpdateButtonLegendText();
        }
    }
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
    // A conversation (the dialog with a portrait): Escape skips it, as on the PC and as the
    // console's skip button (UIConversation::ConsoleCancel; a left click goes to the next line,
    // src/mods/mouse.cpp).
    const bool bTalking = bInGame && UIConversation::CanCancel();
    sgbTalking = bTalking;
    if (sgbSkipTalk.exchange(false) && bTalking && !UIConversation::IsSkipAllButtonOnCooldown())
    {
        UIConversation::ConsoleCancel(GetUIIDNone(), PlayerGetFirstInGame()->nControllerIndex);
    }
    // The map is a screen of its own, not a menu to the game: Tab and Escape close it.
    sgbPlaying = bInGame && !D3ModGameScreenOpen() && !UIMap::IsOpen() && !GameIsPaused();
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
    if (sgbPlaying && sgbTalking && nAction == PC_MENU)
    {
        sgbSkipTalk = true;  // D3ModPcControlsUpdate skips the conversation
        return -1;
    }
    if (sgbPlaying)
    {
        if (nAction <= PC_SKILL5)
        {
            D3ModMouseSkillPressed();
        }
        return sgnPads[nAction];
    }
    if (nAction == PC_MENU || (sgbInGame && (nAction == PC_INVENTORY || nAction == PC_MAP)))
    {
        return PAD_B;
    }
    return -1;
}

// For src/host/keys.cpp, on the input thread: a menu is open (a PC key's menu button is used), and
// a conversation that Escape would skip is up.
extern "C" int d3_pc_in_menu(void)
{
    return On() && sgbReady && !sgbPlaying;
}

extern "C" int d3_pc_talking(void)
{
    return On() && sgbPlaying && sgbTalking;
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

// The first key the player (or the default) gave a pad button's row, if it has one.
static bool RowKey(int nPad, char * szKey, int nSize)
{
    static const int kRowOfPad[16] = {8, 9, 10, 11, 22, 23, 12, 13, 14, 15, 16, 17, 20, 18, 21, 19};  // src/host/keys.cpp's kRows
    if (nPad < 0 || nPad >= 16 || d3_keys_text(kRowOfPad[nPad], szKey, nSize) <= 0)
    {
        return false;
    }
    szKey[strcspn(szKey, ",")] = 0;
    return true;
}

// The key or mouse button that presses a pad button (PAD_*), as the HUD shows it.
static bool PadLabel(int nPad, CRefString & sLabel, bool pictures = true)
{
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
            // The left and right buttons as pictures where the button sheets got them
            // (src/mods/controller_icons.cpp); D3ModPcFitLabel sizes them as a key's name.
            if (pictures && (m == 0 || m == 2) && D3ModIconsHaveMouse())
            {
                sLabel = m == 0 ? "{icon:lmb}" : "{icon:rmb}";
                return true;
            }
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
    char szKey[64];
    if (RowKey(nPad, szKey, sizeof szKey))
    {
        sLabel = szKey;
        return true;
    }
    return false;
}

// For D3ModSkillIconName (src/mods/controller_icons.cpp): with PC-style controls on, the text
// for a binding the game names as a picture ("{icon:button3}", "{icon:r1}"): the key or mouse button that presses it. False
// leaves the picture.
bool D3ModPcKeyLabel(const char * szIcon, CRefString & sLabel)
{
    if (!szIcon || !On())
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
    return PadLabel(nPad, sLabel);
}

// For the skill bar and skills screen (UIConsoleHUD.cpp, UISkillsConsole.cpp patches), with
// PC-style controls on: the key or mouse button for a skill slot's or the potion's button,
// worked out from the button itself. The game's own name for it can't be used for this: from
// the Switch's data it is the Switch's letter as text ("B", "ZL"), not a picture name.
bool D3ModPcSlotLabel(int32 nSlot, const Player * ptPlayer, CRefString & sLabel)
{
    return On() && PadLabel(PadOfGameButton(Controller::GetButtonFromSlot(nSlot, ptPlayer)), sLabel);
}

bool D3ModPcPotionLabel(const Player * ptPlayer, CRefString & sLabel)
{
    return On() && PadLabel(PadOfGameButton(Controller::GetPotionButton(ptPlayer)), sLabel);
}

// The skill bar's and skills screen's binding text is sized for a button picture, and a key's
// name at that size is several times too big (it runs off the bottom of the screen). Before a
// key's name is set there (szText not a picture), the text's size is made to fit the slot: one
// character a little under half the picture's size, LMB about a third. The game's text shrinks
// to fit (ShrinkToFit) and puts its original size back on every SetText, so that original is
// what is changed; the game's own size is kept here and put back for a picture.
void D3ModPcFitLabel(UIText & tText, const char * szText)
{
    static struct { const UIText * ptText; int32 nGameSize; } s_arSizes[48];
    static int s_nSizes = 0;
    int32 nGameSize = 0;
    for (int i = 0; i < s_nSizes; i++)
    {
        if (s_arSizes[i].ptText == &tText)
        {
            nGameSize = s_arSizes[i].nGameSize;
        }
    }
    if (nGameSize == 0)
    {
        nGameSize = tText.m_nFontSizeOriginal;
        if (nGameSize <= 0)
        {
            return;
        }
        if (s_nSizes < 48)
        {
            s_arSizes[s_nSizes].ptText = &tText;
            s_arSizes[s_nSizes].nGameSize = nGameSize;
            s_nSizes++;
        }
    }
    int32 nSize = nGameSize;
    // A mouse picture is drawn at the text's size: a little bigger than a key's name, so it sits
    // under the slot as the keys do rather than at a pad button's size.
    if (On() && szText && (strncasecmp(szText, "{icon:lmb", 9) == 0 || strncasecmp(szText, "{icon:rmb", 9) == 0))
    {
        nSize = (int32)(nGameSize * 0.45f);
        nSize = nSize < 10 ? 10 : nSize;
    }
    else if (On() && szText && szText[0] && szText[0] != '{')
    {
        const size_t nLength = strlen(szText);
        const float flShare = nLength <= 1 ? 0.33f : nLength == 2 ? 0.29f : 0.25f;
        nSize = (int32)(nGameSize * flShare);
        nSize = nSize < 8 ? 8 : nSize;
    }
    tText.m_nFontSizeOriginal = nSize;
    tText.SetFontSize(nSize);
}

// The PC game writes a slot's key small under the slot, not on it. The console's bar sits on
// the screen's bottom edge, leaving no room under its icons (text moved below them is cut off or
// lost), so with PC-style controls on the skill bar's and potion's key text (UIConsoleHUD.cpp's
// patch) is centred on the icon's bottom edge, on its trim. The game's text is centred in a box
// that reaches past the icon's bottom; it is shifted (SetScrollOffsetUIC) by the difference.
// Without the mod the shift is taken off.
void D3ModPcLabelUnder(UIText & tText, const UIWindow & tIcon)
{
    static struct { const UIText * ptText; UIJustifyVertical eJustify; } s_arGame[16];
    static int s_nGame = 0;
    int nIndex = -1;
    for (int i = 0; i < s_nGame; i++)
    {
        if (s_arGame[i].ptText == &tText)
        {
            nIndex = i;
        }
    }
    if (nIndex < 0)
    {
        if (s_nGame >= 16)
        {
            return;
        }
        nIndex = s_nGame++;
        s_arGame[nIndex].ptText = &tText;
        s_arGame[nIndex].eJustify = tText.m_eTextJustifyVertical;
        if (getenv("D3_MOUSE_TRACE"))
        {
            const Rect2D & r = tText.GetWindowRect();
            const Rect2D & i = tIcon.GetWindowRect();
            fprintf(stderr, "pc: label box %.0f,%.0f-%.0f,%.0f icon %.0f,%.0f-%.0f,%.0f justify %d size %d\n",
                    r.left, r.top, r.right, r.bottom, i.left, i.top, i.right, i.bottom,
                    (int)tText.m_eTextJustifyVertical, (int)tText.m_nFontSizeOriginal);
        }
    }
    float flShift = 0.0f;
    if (On())
    {
        const Rect2D & rBox = tText.GetWindowRect();
        // The slots' bottom edge: the icon's, or for the potion (whose icon is smaller than its
        // slot) the same line as the skills', a quarter of the box up from its bottom.
        float flEdge = rBox.bottom - (rBox.bottom - rBox.top) * 0.25f;
        if (tIcon.GetWindowRect().bottom > flEdge)
        {
            flEdge = tIcon.GetWindowRect().bottom;
        }
        flShift = flEdge - 1.0f - (rBox.top + rBox.bottom) * 0.5f;
    }
    tText.SetScrollOffsetUIC(UITEXT_OFFSET_VERTICAL, flShift);
}

// The console legend's controller inputs (Console::CONTROLLER_INPUT_*, ControllerActions.h) as
// the host's pad buttons, or -1 (the sticks). For src/mods/mouse.cpp too, which presses them.
int D3ModPadOfControllerInput(int nInput)
{
    static const int kPad[23] = {-1, -1, -1, -1, PAD_A, PAD_Y, PAD_X, PAD_B, PAD_L, PAD_R, PAD_ZL, PAD_ZR,
                                 PAD_UP, PAD_DOWN, PAD_LEFT, PAD_RIGHT, -1, -1, PAD_MINUS, PAD_PLUS, -1,
                                 PAD_STICK_L, PAD_STICK_R};
    return nInput >= 0 && nInput < 23 ? kPad[nInput] : -1;
}

// The keys of a stick's or the d-pad's directions, for a prompt that shows the whole stick: rows
// of src/host/keys.cpp's kRows. "WASD" when each is a letter, else "Left/Right".
static bool DirectionKeys(const int * pnRows, int nRows, CRefString & sLabel)
{
    std::string sKeys;
    bool bLetters = nRows > 2;
    char arKeys[4][64];
    for (int i = 0; i < nRows; i++)
    {
        if (d3_keys_text(pnRows[i], arKeys[i], sizeof arKeys[i]) <= 0)
        {
            return false;
        }
        arKeys[i][strcspn(arKeys[i], ",")] = 0;
        bLetters = bLetters && strlen(arKeys[i]) == 1;
    }
    for (int i = 0; i < nRows; i++)
    {
        sKeys += i > 0 && !bLetters ? "/" : "";
        sKeys += arKeys[i];
    }
    sLabel = ("[" + sKeys + "]").c_str();
    return true;
}

// For the console button legend (ControllerActions.cpp's patch), with PC-style controls on: the
// key for a controller input in a menu, as a key cap: Enter for A, Escape for B (the PC
// keys' back), the first key the player gave that button's row, or the menu's key for it (Q and E
// for the shoulders, and so on: src/host/keys.cpp, kPcKeys). False keeps the picture.
bool D3ModPcLegendInput(int nInput, CRefString & sLabel)
{
    if (!On())
    {
        return false;
    }
    static const int kLeftStick[4] = {0, 2, 1, 3}, kAcross[2] = {2, 3}, kUpDown[2] = {0, 1};
    static const int kPadAcross[2] = {20, 21}, kPadUpDown[2] = {18, 19};
    switch (nInput)
    {
    case 0: return DirectionKeys(kLeftStick, 4, sLabel);   // CONTROLLER_INPUT_LEFT_STICK
    case 2: return DirectionKeys(kAcross, 2, sLabel);      // ..._LEFT_STICK_HORIZONTAL
    case 3: return DirectionKeys(kUpDown, 2, sLabel);      // ..._LEFT_STICK_VERTICAL
    case 16: return DirectionKeys(kPadAcross, 2, sLabel);  // ..._DPAD_HORIZONTAL
    case 17: return DirectionKeys(kPadUpDown, 2, sLabel);  // ..._DPAD_VERTICAL
    }
    const int nPad = D3ModPadOfControllerInput(nInput);
    if (nPad < 0)
    {
        return false;
    }
    if (nPad == PAD_A || nPad == PAD_B)
    {
        sLabel = nPad == PAD_A ? "[Enter]" : "[Esc]";
        return true;
    }
    char szKey[64];
    if (RowKey(nPad, szKey, sizeof szKey) || d3_keys_menu_text(nPad, szKey, sizeof szKey))
    {
        char szCap[80];
        snprintf(szCap, sizeof szCap, "[%s]", szKey);
        sLabel = szCap;
        return true;
    }
    return false;
}

// For src/mods/mouse.cpp: the pad button a dialog's button names ("[Esc] Cancel", as
// D3ModPcIconText below writes its picture), or -1. bWhole: only a text that is nothing but the
// key ("[Q]" and "[E]" beside a screen's tabs).
int D3ModPcPadOfLabel(const char * szText, bool bWhole)
{
    for (int nInput = 4; szText && szText[0] == '[' && nInput < 23; nInput++)
    {
        const int nPad = D3ModPadOfControllerInput(nInput);
        CRefString sLabel;
        if (nPad >= 0 && D3ModPcLegendInput(nInput, sLabel) &&
            (bWhole ? strcasecmp(szText, sLabel.str()) == 0 : strncasecmp(szText, sLabel.str(), strlen(sLabel.str())) == 0))
        {
            return nPad;
        }
    }
    return -1;
}

// The key for a controller input named in a text: the menu's, or while the hero is played, when
// the menus' keys do other things, the playing one (A and B are the same in both).
static bool TextInput(int nInput, CRefString & sLabel)
{
    const int nPad = D3ModPadOfControllerInput(nInput);
    const bool bPlaying = nPad >= 0 && nPad != PAD_A && nPad != PAD_B && sgbInGame && PlayerGetFirstInGame() != NULL &&
                          !D3ModGameScreenOpen() && !UIMap::IsOpen();
    if (!bPlaying)
    {
        return D3ModPcLegendInput(nInput, sLabel);
    }
    CRefString sKey;
    if (!PadLabel(nPad, sKey))
    {
        return false;
    }
    sLabel = sKey.str()[0] == '{' ? std::string(sKey.str()).c_str() : ("[" + std::string(sKey.str()) + "]").c_str();
    return true;
}

namespace {

// A prompt picture's name ({icon:NAME} in the game's text, named the Xbox way) as the console
// legend's controller input (Console::CONTROLLER_INPUT_*), or -1 for a picture with no key.
int InputOfIconName(const char * szName)
{
    static const struct { const char * szName; int nInput; } kIcons[] = {
        {"button1", 4}, {"button2", 7}, {"button3", 5}, {"button4", 6},
        {"l1", 8}, {"r1", 9}, {"l2", 10}, {"r2", 11},
        {"up", 12}, {"down", 13}, {"left", 14}, {"right", 15},
        {"dpad_up", 12}, {"dpad_down", 13}, {"dpad_left", 14}, {"dpad_right", 15},
        {"minus", 18}, {"back", 18}, {"select", 18}, {"share", 18}, {"view", 18},
        {"plus", 19}, {"start", 19}, {"options", 19}, {"menu", 19},
        {"l3", 21}, {"r3", 22}, {"l_stick", 0}, {"l_stick_H_Button", 2}, {"l_stick_V_Button", 3},
    };
    for (const auto & tIcon : kIcons)
    {
        if (strcasecmp(szName, tIcon.szName) == 0)
        {
            return tIcon.nInput;
        }
    }
    return -1;
}

}  // namespace

// For UIText::SetText (UITextControl.cpp's patch), with PC-style controls on: the controller
// button pictures in a text ({icon:button1} and so on, in dialogs, pop-ups and hints) become the
// keys, as the button legend shows them ([Enter], [Esc], or the key the player gave that button).
// Pictures with no key are kept, and so is one written with the size 1.60: the mods' rows about
// the controller's own buttons (Mods: Controls, the keyboard's rows) mean the button, not a key.
// False when there is nothing to change.
bool D3ModPcIconText(const char * szText, CRefString & sOut)
{
    if (szText == NULL || !On())
    {
        return false;
    }
    const char * szFirst = NULL;
    for (const char * p = szText; *p; p++)
    {
        if (p[0] == '{' && strncasecmp(p + 1, "icon:", 5) == 0)
        {
            szFirst = p;
            break;
        }
    }
    if (szFirst == NULL)
    {
        return false;
    }
    static const bool s_bTrace = getenv("D3_MOUSE_TRACE") != NULL;
    std::string sResult(szText, szFirst - szText);
    bool bChanged = false;
    for (const char * p = szFirst; *p;)
    {
        if (p[0] == '{' && strncasecmp(p + 1, "icon:", 5) == 0)
        {
            const char * szName = p + 6;
            const char * szClose = strchr(szName, '}');
            if (szClose != NULL)
            {
                size_t nName = strcspn(szName, ",}");
                char szIcon[48];
                CRefString sLabel;
                if (nName < sizeof szIcon && strncmp(szName + nName, ",1.60}", 6) != 0)
                {
                    memcpy(szIcon, szName, nName);
                    szIcon[nName] = 0;
                    const int nInput = InputOfIconName(szIcon);
                    if (nInput >= 0 && TextInput(nInput, sLabel))
                    {
                        sResult += sLabel.str();
                        bChanged = true;
                        p = szClose + 1;
                        continue;
                    }
                    static std::string s_sTraced;  // once per name
                    if (s_bTrace && s_sTraced.find(std::string(",") + szIcon + ",") == std::string::npos)
                    {
                        s_sTraced += std::string(",") + szIcon + ",";
                        fprintf(stderr, "pc: icon %s kept in text\n", szIcon);
                    }
                }
                sResult.append(p, szClose + 1 - p);
                p = szClose + 1;
                continue;
            }
        }
        sResult += *p++;
    }
    if (!bChanged)
    {
        return false;
    }
    sOut = sResult.c_str();
    return true;
}

// For UIText::SetText's patch, after D3ModPcIconText: a text that was nothing but a button's picture
// ("{icon:button1,2.0}", the prompts beside a dialog's Accept and a screen's tabs) sits in a box the
// size of the picture, and a key's name at that size ran out of it. The text's size is made to
// fit the name in the box; the game's own size (put back at every SetText, so that is what is
// changed) comes back with the next other text. szKey is NULL for a text without a key.
void D3ModPcFitKey(UIText & tText, const char * szGameText, const char * szKey)
{
    struct Size { int32 nGame, nOurs; };
    static std::unordered_map<const UIText *, Size> s_mapSizes;
    auto it = s_mapSizes.find(&tText);
    if (it != s_mapSizes.end())
    {
        // Another text at the same address since has a size of its own.
        if (tText.m_nFontSizeOriginal == it->second.nOurs)
        {
            tText.m_nFontSizeOriginal = it->second.nGame;
            tText.SetFontSize(it->second.nGame);
        }
        s_mapSizes.erase(it);
    }
    const char * szClose = szKey ? strchr(szGameText, '}') : NULL;
    if (szClose == NULL || szGameText[0] != '{' || szClose[1] != 0 || szKey[0] != '[')
    {
        return;
    }
    const int32 nGame = tText.m_nFontSizeOriginal;
    Rect2D rBox;
    tText.GetTextRegionRectUIC(rBox);
    // A character of the game's fonts is a little over half as wide as the font's size.
    const float flWidth = (rBox.right - rBox.left) / (0.6f * strlen(szKey));
    int32 nSize = (int32)Math::Min(flWidth, (rBox.bottom - rBox.top) * 0.55f);
    nSize = Math::Max((int32)8, Math::Min(nSize, nGame));
    static const bool s_bTrace = getenv("D3_MOUSE_TRACE") != NULL;
    if (s_bTrace)
    {
        fprintf(stderr, "pc: key %s for %s in %.0fx%.0f, size %d -> %d\n", szKey, szGameText, rBox.right - rBox.left,
                rBox.bottom - rBox.top, nGame, nSize);
    }
    if (nGame <= 0 || nSize >= nGame)
    {
        return;
    }
    s_mapSizes[&tText] = Size{nGame, nSize};
    tText.m_nFontSizeOriginal = nSize;
    tText.SetFontSize(nSize);
}

// For the console HUD's skill update (UIConsoleHUD.cpp's UpdateSkills): true while the skill bar
// should take the PC's order, 1 2 3 4 LMB RMB (the mod on, one local player).
bool D3ModPcSkillOrder()
{
    return On() && PlayerGetLocalPlayerCount() <= 1;
}

// The script HUD uses the same numbered skills and bindings as the PC keys.
// ImGui displays text labels, including LMB and RMB, without game markup.
int D3ModScriptSkill(int index, const Player * player, int & pad, CRefString & label)
{
    int slot = index == 0 ? 0 : kSkillSlot[index - 1];
    pad = PadOfGameButton(Controller::GetButtonFromSlot(slot, player));
    if (!On() || !PadLabel(pad, label, false))
    {
        char key[64];
        label = RowKey(pad, key, sizeof key) ? key : "Unbound";
    }
    return slot;
}
