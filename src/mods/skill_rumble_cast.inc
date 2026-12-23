// Rumble for every skill (setting skill_rumble, issue 530), included into a patched copy of
// X/Client/CPlayerInput.cpp just before CPlayerUsePowerOnTarget, which calls
// sD3ModSkillRumbleCast each time a local player uses a power. How it feels is in
// src/mods/skill_rumble.inc; this works out how heavy the skill is.
#include <stdio.h>
#include <string.h>

void D3ModSkillRumbleCast(int32 nController, float flWeight);  // src/mods/skill_rumble.inc

// 0-1. The game has no "how hard does it feel" value, so what a skill costs stands in for it:
// long cooldowns are the big moments, spenders hit harder than the free skills used all the time.
static float sD3ModSkillWeight(const ActorCommonData & tACD, SNO snoPower)
{
    AutoPowerDefinitionR pdefPower(snoPower);
    // The skill's own cooldown, before the hero's cooldown reduction.
    const float flCooldown = PowerGetFormulaValue(&tACD, pdefPower, TAG_POWER_COOLDOWN, -1, -1, 0);
    if (flCooldown >= 60.0f) return 1.0f;
    if (flCooldown >= 20.0f) return 0.85f;
    if (flCooldown >= 5.0f) return 0.7f;
    // Corpse Explosion is free and has no cooldown, but is a blast every time.
    if (strstr(SNOToString(POWER_SNO, snoPower).str(), "CorpseExplosion")) return 0.7f;
    if (flCooldown > 0.0f) return 0.55f;
    const float flCost = PowerGetFormulaValue(&tACD, pdefPower,
        PowerIsChannelled(tACD, pdefPower) ? TAG_POWER_COST_CONTINUAL_RESOURCE : TAG_POWER_COST_RESOURCE, -1, -1, 0);
    if (flCost > 0.0f) return 0.4f + 0.15f * (flCost < 50.0f ? flCost / 50.0f : 1.0f);
    return 0.3f;
}

static void sD3ModSkillRumbleCast(const Player * ptPlayer, const ActorCommonData & tACD, SNO snoPower, SNO snoButtonPower)
{
    if (!d3_mod_on("skill_rumble") || !PlayerIsLocal(ptPlayer->nPlayerIndex))
        return;
    // Only skills on the skill bar: walking, talking, doors and potions are powers too.
    BOOL bSkill = FALSE;
    for (int32 i = 0; i < 6 && !bSkill; i++)
    {
        const SNO snoSlot = PlayerGetHotbarBtnAssignment(ptPlayer, i).m_snoPower;
        bSkill = snoSlot != SNO_NONE && (snoSlot == snoPower || snoSlot == snoButtonPower);
    }
    const int32 nPlayer = ptPlayer->nPlayerIndex;
    if (!bSkill || nPlayer < 0 || nPlayer >= 4)
        return;
    // A held channel is asked for again and again: only its start counts, its hits do the rest.
    static SNO s_snoLast[4];
    static uint32 s_dwLast[4];
    const uint32 dwNow = CGameGetClientTicks();
    const BOOL bHeld = ptPlayer->tClientInfo.snoCurrentChannelledPower == snoPower ||
                       ptPlayer->tClientInfo.snoCurrentClientWalkPower == snoPower;
    const BOOL bAgain = s_snoLast[nPlayer] == snoPower && dwNow - s_dwLast[nPlayer] < (bHeld ? 60u : 6u);
    s_snoLast[nPlayer] = snoPower;
    s_dwLast[nPlayer] = dwNow;
    if (bAgain)
        return;
    const float flWeight = sD3ModSkillWeight(tACD, snoPower);
    D3ModSkillRumbleCast(ptPlayer->nControllerIndex, flWeight);
    static int s_nLogged;
    if (s_nLogged < 40)
    {
        s_nLogged++;
        fprintf(stderr, "skill rumble: pad %d used %s, weight %.2f\n", (int)ptPlayer->nControllerIndex,
                SNOToString(POWER_SNO, snoPower).str(), flWeight);
    }
}
