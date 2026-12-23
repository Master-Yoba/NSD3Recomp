// Appended to the decomp's X/Client/Vibration.cpp by patches/X/Client/Vibration.cpp.patch.
//
// Rumble for every skill (setting skill_rumble, issue 530). The game only rumbles where its
// effects have a vibration attached, which few skills do. With the setting on:
//   - using a skill from the skill bar gives a short pulse (D3ModSkillRumbleCast, called with the
//     skill's weight from src/mods/skill_rumble_cast.inc: 0-1, from its cooldown and cost);
//   - its hits give another, stronger with more enemies hit at once and with critical hits
//     (D3ModSkillRumbleHit, from the hit effects the server sends, so it works online too).
// Pets' hits arrive under their owner's name, so hits only count shortly after a skill was used
// or while one is channelled.
// Rumbling again and again tires: light skills used over and over fade to about half, heavy
// ones hardly fade. After a second without a pulse the strength comes back.
// The game's own rumble is left as it is; the stronger of the two plays. The setting vibration
// (light, normal, strong, off) scales both.
#include <stdio.h>

namespace {

enum { kD3RumbleHitWindow = 1500, kD3RumbleBurst = 120, kD3RumbleRest = 1000 };  // milliseconds

struct D3SkillRumble
{
    float flWeight;       // the last skill used
    uint32 msCast;        // when it was used
    BOOL bCast;           // one was used in this game
    float flPulse;        // the pulse playing: strength 0-1, start and length
    uint32 msPulse;
    uint32 msLength;
    BOOL bPulse;
    uint32 msBurst;       // hits close together count as one bigger hit
    int32 nBurst;
    BOOL bBurstCrit;
    ACDID idLastTarget;   // in local co-op each player gets the same hit
    uint32 dwLastTick;
    float flTired;        // 0 fresh, 1 rumbled non-stop for a while
    uint32 msUpdate;
};
D3SkillRumble sgtD3SkillRumble[4];

uint32 sD3RumbleNow() { return (uint32)Blizzard::Time::Milliseconds(); }

float sD3RumbleLevel(const D3SkillRumble & t, uint32 msNow)
{
    if (!t.bPulse || msNow - t.msPulse >= t.msLength)
        return 0.0f;
    // Full for the first half, then fading out.
    const float flLeft = 2.0f * (1.0f - (float)(msNow - t.msPulse) / (float)t.msLength);
    return t.flPulse * (flLeft < 1.0f ? flLeft : 1.0f);
}

void sD3RumblePulse(D3SkillRumble & t, float flStrength, uint32 msLength, uint32 msNow)
{
    flStrength *= 1.0f - 0.65f * t.flTired * (1.0f - t.flWeight);
    if (flStrength > 1.0f)
        flStrength = 1.0f;
    if (flStrength < sD3RumbleLevel(t, msNow))
        return;
    t.flPulse = flStrength;
    t.msPulse = msNow;
    t.msLength = msLength;
    t.bPulse = TRUE;
}

}  // namespace

void D3ModSkillRumbleCast(int32 nController, float flWeight)
{
    if (nController < 0 || nController >= 4)
        return;
    D3SkillRumble & t = sgtD3SkillRumble[nController];
    const uint32 msNow = sD3RumbleNow();
    t.flWeight = flWeight;
    t.msCast = msNow;
    t.bCast = TRUE;
    sD3RumblePulse(t, 0.8f * flWeight, 90 + (uint32)(110.0f * flWeight), msNow);
}

void D3ModSkillRumbleHit(ACDID idAttacker, ACDID idTarget, BOOL bCrit)
{
    if (idAttacker == idTarget || !d3_mod_on("skill_rumble") || !ACDIsPlayer(idAttacker) || !PlayerIsLocal(idAttacker))
        return;
    const Player * ptPlayer = PlayerGetByACD(idAttacker);
    if (!ptPlayer || ptPlayer->nControllerIndex < 0 || ptPlayer->nControllerIndex >= 4)
        return;
    D3SkillRumble & t = sgtD3SkillRumble[ptPlayer->nControllerIndex];
    const uint32 msNow = sD3RumbleNow();
    const BOOL bHeld = ptPlayer->tClientInfo.snoCurrentChannelledPower != SNO_NONE ||
                       ptPlayer->tClientInfo.snoCurrentClientWalkPower != SNO_NONE;
    if (!t.bCast || (!bHeld && msNow - t.msCast > kD3RumbleHitWindow))
        return;
    const uint32 dwTick = CGameGetClientTicks();
    if (t.idLastTarget == idTarget && t.dwLastTick == dwTick)
        return;
    t.idLastTarget = idTarget;
    t.dwLastTick = dwTick;
    if (t.nBurst == 0 || msNow - t.msBurst > kD3RumbleBurst)
    {
        t.msBurst = msNow;
        t.nBurst = 0;
        t.bBurstCrit = FALSE;
    }
    t.nBurst++;
    t.bBurstCrit = t.bBurstCrit || bCrit;
    const int32 nMore = t.nBurst - 1 < 5 ? t.nBurst - 1 : 5;
    sD3RumblePulse(t, 0.7f * t.flWeight + 0.05f * (float)nMore + (t.bBurstCrit ? 0.1f : 0.0f),
                   90 + (uint32)(110.0f * t.flWeight), msNow);
    static int s_nLogged;
    if (s_nLogged < 40)
    {
        s_nLogged++;
        fprintf(stderr, "skill rumble: pad %d hit, %d at once%s, strength %.2f, tired %.2f\n", (int)ptPlayer->nControllerIndex,
                (int)t.nBurst, t.bBurstCrit ? ", critical" : "", t.flPulse, t.flTired);
    }
}

// Once a frame for each controller, with the game's own rumble; returns the one to play.
static float sD3ModSkillRumble(int32 nController, float flGame)
{
    D3SkillRumble & t = sgtD3SkillRumble[nController];
    if (!d3_mod_on("skill_rumble"))
    {
        t.bPulse = FALSE;
        return flGame;
    }
    const uint32 msNow = sD3RumbleNow();
    float flLevel = sD3RumbleLevel(t, msNow);
    if (flLevel <= 0.0f)
        t.bPulse = FALSE;
    const uint32 msStep = msNow - t.msUpdate;
    t.msUpdate = msNow;
    const float flStep = (msStep < 100 ? (float)msStep : 100.0f) / 1000.0f;
    // Between the swings of an ordinary attack it neither tires nor recovers.
    if (t.bPulse)
        t.flTired += flStep / 1.5f;
    else if (msNow - t.msPulse > kD3RumbleRest)
        t.flTired -= flStep / 1.5f;
    t.flTired = t.flTired < 0.0f ? 0.0f : t.flTired > 1.0f ? 1.0f : t.flTired;
    // Steps of a twentieth, so a fading pulse doesn't send the controller a new value every frame.
    flLevel = (float)(int32)(flLevel * 20.0f + 0.5f) / 20.0f;
    return flLevel > flGame ? flLevel : flGame;
}
