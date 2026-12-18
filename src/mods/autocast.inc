// Auto-cast skills (issue #313), included into a patched copy of X/Client/CPlayerInput.cpp
// just before PlayerInputUpdate, which calls sD3ModAutoCast once a frame for each local
// player (cmake/DecompSources.cmake). It sees the file's own declarations.
//
// Like the PC's num-lock trick, a skill slot can be set to cast by itself:
//   autocast_1 .. autocast_6  "ready": whenever its cooldown is done and the hero can cast it
//                             "buff":  when the skill's buff (the timer the game shows on its
//                                      skill button) is gone or about to end
//                             "every": every autocast_every seconds, for gear that wants a skill
//                                      used regularly (the Elusive Ring, set bonuses)
//                             anything else: off
//   autocast_every            seconds between casts in "every" mode (unset or -1: 7)
//   autocast_lead             seconds before the buff ends to cast again (unset or -1: 1)
//   autocast_town             also cast in town (default off)
// Skill N is numbered as the game's controller screen (and Mods: Controls) numbers it.
// The settings are shared by every local player; each casts from their own skill bar.
//
// The cast goes through the same calls as holding the skill's button (CPlayerConsoleUseSkill
// on the held-button target), so the game's own rules apply: resource, range, animation
// locks. A cast the game turns down (an animation that can't be interrupted, say) is simply
// tried again a few frames later. A channel (Whirlwind, Strafe) is treated as holding the
// skill's button would: the cast is asked for and the game decides whether it cuts in.
// After each auto-cast's animation ends the hero is left free for a moment (kD3AutoGap), so a
// skill with no cooldown can't keep the hero busy and the player's own presses (the Town
// Portal's) still go off. Nothing is tried while the game is paused, in cutscenes,
// with a menu or dialog open, while the hero is dead or can't start powers.

#include <stdio.h>
#include <string.h>
#include <strings.h>

namespace Console { namespace Screens { BOOL IsScreenSetOpen(); BOOL IsModalDialogVisible(); } }
BOOL GameIsPaused();
BOOL GameIsSoftPaused();
namespace UIBuffs { void EnumBuffsOnSkillButton(SNO snoPower, blz::function<void(SortedBuff &)> fnCallback); }  // UIBuffs.cpp, not in its header
BOOL PowerGetBuffAttributes(int32 nBuffIndex, Attrib & eAttribStart, Attrib & eAttribEnd, Attrib & eAttribCount);  // X/Common/Powers/PowersCommon.cpp

namespace {

enum { kD3AutoSlots = 6, kD3AutoPlayers = 4 };
// Skill N (1-6) -> the skill bar's slot (HotbarButtonData index), as src/mods/controls.cpp.
const int32 kD3AutoSlot[kD3AutoSlots] = {0, 4, 3, 2, 5, 1};
enum { AUTO_OFF, AUTO_READY, AUTO_BUFF, AUTO_EVERY };
enum { kD3AutoGap = 40 };  // ticks left free after an auto-cast's animation ends

struct D3AutoState
{
    uint32 dwNextTry;       // client tick of the next attempt
    uint32 dwCastAt;        // client tick of the last cast sent (0: none yet)
    uint32 dwFirstCast;     // buff mode: client tick of the first cast with no buff seen yet
    uint32 dwLogAt;         // client tick of the last log line for this slot
    SNO snoLast;            // the power the slot had last time
    BOOL bBuffSeen;         // a buff has shown for this power since it was put on the slot
    BOOL bNoBuff;           // buff mode found no buff after casting: stop and say so
    BOOL bWaitAnim;         // just cast: wait for its animation to end, then leave a gap
};
D3AutoState sgtD3Auto[kD3AutoPlayers][kD3AutoSlots];
// The Town Portal's cast (the Stone of Recall power) isn't a channel the client tracks, and
// a cast of ours cuts it short: once a player starts it, auto-cast waits for it to finish.
uint32 sgdwD3AutoRecallUntil[kD3AutoPlayers];
BOOL sgbD3AutoRecallSeen[kD3AutoPlayers];

// The client tick seen last. The client's ticks start again from 0 in every game, so after
// leaving to the main menu (to reset bounties, say) the next game's ticks are behind the
// waits saved in the last one: without a reset, auto-cast stays quiet until the new game
// catches up, which can be many minutes (issue #313).
uint32 sgdwD3AutoLastTick;

void sD3AutoReset()
{
    memset(sgtD3Auto, 0, sizeof sgtD3Auto);
    memset(sgdwD3AutoRecallUntil, 0, sizeof sgdwD3AutoRecallUntil);
    memset(sgbD3AutoRecallSeen, 0, sizeof sgbD3AutoRecallSeen);
}

struct D3AutoSettings
{
    unsigned nGeneration;
    int32 arMode[kD3AutoSlots];
    uint32 dwLeadTicks;
    uint32 dwEveryTicks;
    BOOL bTown;
    BOOL bAny;
};

const D3AutoSettings & sD3AutoSettings()
{
    static D3AutoSettings tSettings = {~0u, {0}, 60, 420, FALSE, FALSE};
    const unsigned nGeneration = d3_mod_generation();
    if (tSettings.nGeneration != nGeneration)
    {
        // Any setting's change counts here (the camera zoom saves itself, for one), so read the
        // auto-cast ones again and start afresh only when one of them changed.
        const D3AutoSettings tBefore = tSettings;
        tSettings.nGeneration = nGeneration;
        tSettings.bAny = FALSE;
        for (int32 i = 0; i < kD3AutoSlots; i++)
        {
            char szName[16];
            snprintf(szName, sizeof szName, "autocast_%d", (int)(i + 1));
            const char * szValue = d3_mod_str(szName);
            tSettings.arMode[i] = strcasecmp(szValue, "ready") == 0 ? AUTO_READY
                                : strcasecmp(szValue, "buff") == 0  ? AUTO_BUFF
                                : strcasecmp(szValue, "every") == 0 ? AUTO_EVERY
                                                                    : AUTO_OFF;
            tSettings.bAny = tSettings.bAny || tSettings.arMode[i] != AUTO_OFF;
        }
        float flLead = d3_mod_float("autocast_lead", -1.0f);
        if (flLead < 0.0f) flLead = 1.0f;  // unset, or the row's "-1": the default
        if (flLead > 30.0f) flLead = 30.0f;
        tSettings.dwLeadTicks = (uint32)(flLead * 60.0f + 0.5f);
        float flEvery = d3_mod_float("autocast_every", -1.0f);
        if (flEvery < 0.0f) flEvery = 7.0f;  // unset, or the row's "-1": the default
        if (flEvery < 0.5f) flEvery = 0.5f;
        if (flEvery > 120.0f) flEvery = 120.0f;
        tSettings.dwEveryTicks = (uint32)(flEvery * 60.0f + 0.5f);
        tSettings.bTown = d3_mod_on("autocast_town");
        // A changed auto-cast setting gives every slot a fresh start (and a buff-less skill
        // another go). Another setting's change leaves the waits alone: resetting them cast
        // "every" skills at once and could cut a Town Portal short.
        if (memcmp(tBefore.arMode, tSettings.arMode, sizeof tSettings.arMode) != 0 ||
            tBefore.dwLeadTicks != tSettings.dwLeadTicks || tBefore.dwEveryTicks != tSettings.dwEveryTicks ||
            tBefore.bTown != tSettings.bTown)
        {
            sD3AutoReset();
        }
    }
    return tSettings;
}

// The time left on the longest buff the game shows on this skill's button for this player,
// in server ticks; 0 when there is none. bAny: whether any such buff is up at all (a buff
// with no end, such as a stance, counts as up for good).
uint32 sD3AutoBuffLeft(SNO snoPower, const Player * ptPlayer, const ActorCommonData & tACD, BOOL & bAny)
{
    bAny = FALSE;
    uint32 dwLeft = 0;
    const uint32 dwNow = CGameGetPredictedServerTime();
    UIBuffs::EnumBuffsOnSkillButton(snoPower, [ptPlayer, &tACD, dwNow, &bAny, &dwLeft](UIBuffs::SortedBuff & tBuff) {
        if (tBuff.ptPlayer != ptPlayer || tBuff.fIsDebuff)
            return;
        Attrib eAttribStart, eAttribEnd, eAttribCount;
        if (!PowerGetBuffAttributes(tBuff.nBuffIdx, eAttribStart, eAttribEnd, eAttribCount))
            return;
        if (tACD.AttributesGetInt(MakeAttribKey(eAttribCount, tBuff.snoPower)) <= 0)
            return;
        const uint32 dwEnd = (uint32)tACD.AttributesGetInt(MakeAttribKey(eAttribEnd, tBuff.snoPower));
        const uint32 dwStart = (uint32)tACD.AttributesGetInt(MakeAttribKey(eAttribStart, tBuff.snoPower));
        if (dwEnd == 0 && dwStart == 0)
        {
            bAny = TRUE;            // no timer: up until something ends it
            dwLeft = 0xffffffffu;
            return;
        }
        if (dwEnd > dwNow)
        {
            bAny = TRUE;
            if (dwEnd - dwNow > dwLeft) dwLeft = dwEnd - dwNow;
        }
    });
    return dwLeft;
}

void sD3ModAutoCast(Player * ptPlayer)
{
    const D3AutoSettings & tSettings = sD3AutoSettings();
    // A new game (its ticks went back): drop every wait and timer saved in the last one.
    const uint32 dwTick = CGameGetClientTicks();
    if (dwTick < sgdwD3AutoLastTick)
        sD3AutoReset();
    sgdwD3AutoLastTick = dwTick;
    if (!tSettings.bAny || !ptPlayer)
        return;
    const int32 nPlayer = ptPlayer->nPlayerIndex;
    if (nPlayer < 0 || nPlayer >= kD3AutoPlayers)
        return;
    if (GameIsPaused() || GameIsSoftPaused() || CGameInScriptedSequence() ||
        Console::Screens::IsScreenSetOpen() || Console::Screens::IsModalDialogVisible())
        return;
    ActorCommonData * ptACD = ACDTryToGet(ptPlayer->idPlayerACD);
    if (!ptACD)
        return;
    if (ptACD->AttributesGetFloat(FastAttribKey(ATTRIBUTE_HITPOINTS_CUR)) <= 0.0f ||
        ptACD->AttributesGetInt(FastAttribKey(ATTRIBUTE_CANT_START_DISPLAYED_POWERS)))
        return;
    if (!tSettings.bTown && ACDIsInTown(*ptACD))
        return;
    // Channelling (Whirlwind, Strafe): asked for as a held button asks, and the game decides.
    const BOOL bChannelling = ptPlayer->tClientInfo.snoCurrentChannelledPower != SNO_NONE;

    const uint32 dwNow = dwTick;
    const SNO snoRecall = GlobalSNOGet(GLOBALSNO_POWERS_USE_STONE_OF_RECALL);
    const BOOL bRecall = ptPlayer->tClientInfo.snoCurrentPower == snoRecall || ptPlayer->tClientInfo.snoCurrentAnimPower == snoRecall;
    if (bRecall && !sgbD3AutoRecallSeen[nPlayer])
    {
        sgdwD3AutoRecallUntil[nPlayer] = dwNow + 360;  // the cast takes about 5 s; a little over
        fprintf(stderr, "auto-cast: player %d started Town Portal, waiting\n", (int)(nPlayer + 1));
    }
    sgbD3AutoRecallSeen[nPlayer] = bRecall;
    if ((int32)(sgdwD3AutoRecallUntil[nPlayer] - dwNow) > 0)
        return;
    for (int32 i = 0; i < kD3AutoSlots; i++)
    {
        const int32 eMode = tSettings.arMode[i];
        if (eMode == AUTO_OFF)
            continue;
        D3AutoState & tState = sgtD3Auto[nPlayer][i];
        const SNO snoPower = PlayerGetHotbarBtnAssignment(ptPlayer, kD3AutoSlot[i]).m_snoPower;
        if (snoPower != tState.snoLast)
        {
            memset(&tState, 0, sizeof tState);
            tState.snoLast = snoPower;
        }
        if (snoPower == SNO_NONE || tState.bNoBuff || (int32)(dwNow - tState.dwNextTry) < 0)
            continue;
        if (tState.bWaitAnim)
        {
            if (ptPlayer->tClientInfo.snoCurrentAnimPower == snoPower && dwNow - tState.dwCastAt < 300)
            {
                tState.dwNextTry = dwNow + 2;  // still playing
                continue;
            }
            tState.bWaitAnim = FALSE;
            tState.dwNextTry = dwNow + kD3AutoGap;
            continue;
        }
        if (eMode == AUTO_EVERY && tState.dwCastAt != 0 && dwNow - tState.dwCastAt < tSettings.dwEveryTicks)
            continue;

        if (eMode == AUTO_BUFF)
        {
            BOOL bAny = FALSE;
            const uint32 dwLeft = sD3AutoBuffLeft(snoPower, ptPlayer, *ptACD, bAny);
            if (bAny)
                tState.bBuffSeen = TRUE;
            if (bAny && dwLeft > tSettings.dwLeadTicks)
                continue;
            // Cast once and saw no buff come up within 3 seconds: this skill shows none, so
            // buff mode can't tell when to cast it again. Stop rather than cast it non-stop.
            if (!tState.bBuffSeen && tState.dwFirstCast != 0 && dwNow - tState.dwFirstCast > 180)
            {
                tState.bNoBuff = TRUE;
                fprintf(stderr, "auto-cast: player %d skill %d (power %d) shows no buff; buff mode stops for it (use When ready)\n",
                        (int)(nPlayer + 1), (int)(i + 1), (int)snoPower);
                continue;
            }
            // Just cast and the buff isn't up yet: give the server a moment.
            if (tState.dwCastAt != 0 && dwNow - tState.dwCastAt < 45 && !bAny)
                continue;
        }

        if (!PowerIsCoolDownDone(*ptACD, snoPower))
            continue;
        // Out of resource, charges or otherwise unable: wait quietly, without the game's
        // "not enough" message each frame.
        if (PowerACDCanStartPowerFailureReasons(*ptACD, AutoPowerDefinitionR(snoPower), NULL, FALSE, FALSE))
        {
            tState.dwNextTry = dwNow + 6;
            continue;
        }

        ResolvedClick tResolvedClick;
        // Resolved as a fresh press that looks for monsters but not for things to use: a held
        // button's resolve finds nothing here, and with gizmos on a skill next to an NPC turns
        // into talking to them.
        CPlayerUtilResolveConsoleButton(snoPower, tResolvedClick, ptPlayer, FALSE, TRUE, FALSE);
        if (tResolvedClick.snoPower == SNO_NONE)
        {
            tState.dwNextTry = dwNow + 6;
            continue;
        }
        if (CPlayerConsoleUseSkill(ptPlayer, tResolvedClick, FALSE, bChannelling))
        {
            tState.dwCastAt = dwNow ? dwNow : 1;
            if (eMode == AUTO_BUFF && !tState.bBuffSeen && tState.dwFirstCast == 0)
                tState.dwFirstCast = tState.dwCastAt;
            tState.dwNextTry = dwNow + 6;  // then wait for its animation (bWaitAnim)
            tState.bWaitAnim = TRUE;
            // At most one line every 5 seconds a slot, so a skill cast non-stop doesn't flood
            // the log.
            if (tState.dwLogAt == 0 || dwNow - tState.dwLogAt >= 300)
            {
                tState.dwLogAt = dwNow ? dwNow : 1;
                fprintf(stderr, "auto-cast: player %d skill %d cast power %d (%s)\n", (int)(nPlayer + 1), (int)(i + 1),
                        (int)snoPower, eMode == AUTO_BUFF ? "buff" : eMode == AUTO_EVERY ? "every" : "ready");
            }
            break;  // one cast a frame; the others get their turn next frame
        }
        // Turned down (mid-animation, say): try again shortly.
        tState.dwNextTry = dwNow + 4;
    }
}

}  // namespace
