// Events offline (the events setting, D3_MOD_EVENTS). On the Switch, Blizzard's lobby switched these on by
// setting the game's "Perk" and "AnniversaryEvent" cvars; offline they keep their
// defaults, so CMake changes the defaults instead (cmake/DecompSources.cmake):
//
//   Anniversary  AnniversaryEvent.Status = 1 (event running) opens the Darkening of
//                Tristram, and Perk.AnniversaryEnabled gives the anniversary buff (which
//                theme.cpp turns off while any community buff is on, issue 152). Without
//                the mod the dungeon still opens each January, from the game's own dates.
//   CowLevel     Perk.EasterEggWorldEnabled, which the server turns into the game flag
//                TotallyNotACowLevel.
//   SecretAreas  Development Hell (a1dun_crypt_dev_hell, the developers' crypt under the
//                Act 1 graveyard, with Jay Wilson among its named Unburied) and the Quality
//                Well (a1trDun_Cave_QA_Well). Their entrances' scripts, dev_hell_percent and
//                QA_well_percent, keep the entrance in adventure mode only when a random
//                number beats a chance of 0.0, which never happens. D3ModEventsScript
//                changes that 0.0 to 2.0 as the script loads, so the entrance always stays
//                (still in adventure mode only, as the script asks).
//
//   UdderCowlamity  Blizzard's March event (issue 536): Kanai on the Immortal Throne opens a
//                portal to Kanai's Stomping Grounds in March, and the Mysterious Chest is there
//                from the 24th, and the braziers on the way to the throne light up. Two
//                conductor scripts ask for the date (the throne's and the braziers');
//                sCowlamityScript makes their checks always pass. CowLevel has no part in it.
//
//   HolidayGifts Blizzard's 2022 holiday event: goblins and Greater Rift Guardians drop the
//                Holiday Gift the data still holds (src/mods/holiday_gifts.inc, issue 366).
//
// The double blood shards and double rift keystones events are community buffs, which the
// season theme mod (theme.cpp) turns on. This file only reports, once a hero is in a game,
// what the game made of the settings.
#include "X/Common/ActorCommonData.h"
#include "X/Common/Player.h"
#include "X/Server/LuaScript/ScriptUtil.h"
#include "X/Sigma/DataStructures/XVar.h"

#include "X/Server/Definitions/ScriptDefinition.h"

#include <stdio.h>
#include <string.h>

extern XVarInt32 s_varAnniversaryEventStatus;     // X/Common/OnlineService/OnlineService.cpp
extern XVarBool s_varAnniversaryPerkEnabled;      // X/Common/CommunityBuffs.cpp
extern XVarBool s_varEasterEggWorldPerkEnabled;

void D3ModEventsUpdate()
{
    static bool bLogged = false;
    if (bLogged || PlayerGetFirstInGame() == NULL)
    {
        return;
    }
    bLogged = true;
    fprintf(stderr, "events: anniversary status %d (dungeon flag %d), anniversary buff %d, cow level %d (flag %d)\n",
            (int)s_varAnniversaryEventStatus.Get(), (int)GameFlagIsSet("RetroAnniversaryEvent_Dungeon"),
            (int)s_varAnniversaryPerkEnabled.Get(), (int)s_varEasterEggWorldPerkEnabled.Get(),
            (int)GameFlagIsSet("TotallyNotACowLevel"));
}

// Udder Cowlamity's date checks, in two conductors. Each comparison is a Lua 5.1 instruction
// followed by the jump taken when it fails. The mod makes it compare the register with itself,
// which always passes, and puts the game's own instruction back when the event is off. Found by
// the pair of words, which are unique in each script; unless all of a script's pairs are there
// once, that script is left alone.
struct CowlamityCheck
{
    uint32 dwGame, dwOpen, dwJump;
};

// The Immortal Throne's conductor (436287) compares the date in three places: the fire lake and
// Kanai need month == 3, and the chest needs month == 3 and day >= 24 (its other checks, day 1 to
// 31, always pass).
static const CowlamityCheck sarThroneChecks[] = {
    {0x02414017, 0x02010017, 0x8004c016},   // fire lake: month == 3
    {0x02414017, 0x02010017, 0x80024016},   // chest: month == 3
    {0x87010019, 0x02010019, 0x80018016},   // chest: 24 <= day
    {0x02484017, 0x02010017, 0x80028016},   // Kanai: month == 3
};

// The braziers along the way to the throne (Brazier_Coals A000 to A007) are lit by another
// conductor, 449509 (P4_Ruins_KKG_Prologue_Outdoor, placed by the FireOn marker set), which stops
// at once unless the month matches (issue 536 follow-up). That month is 3 in the Switch data and
// 10 in the PS4 data, so on PS4 data the braziers otherwise only light in October.
static const CowlamityCheck sarBrazierChecks[] = {
    {0x01458017, 0x01008017, 0x80018016},   // month == K22 (3 or 10), else ConductorStop
};

static void sCowlamityScript(const ScriptDefinition * ptScriptDef, const char * szName,
                             const CowlamityCheck * ptChecks, int nChecks)
{
    unsigned char * pData = (unsigned char *)ptScriptDef->pCompiledData;
    const uint32 dwSize = ptScriptDef->serCompiledData.dwSize;
    unsigned char * apFound[8] = {};
    if (nChecks > (int)(sizeof(apFound) / sizeof(apFound[0])))
    {
        return;
    }
    for (int n = 0; n < nChecks; n++)
    {
        int nFound = 0;
        for (uint32 i = 0; i + 8 <= dwSize; i++)
        {
            uint32 adw[2];
            memcpy(adw, pData + i, sizeof(adw));
            if (adw[1] == ptChecks[n].dwJump && (adw[0] == ptChecks[n].dwGame || adw[0] == ptChecks[n].dwOpen))
            {
                apFound[n] = pData + i;
                nFound++;
            }
        }
        if (nFound != 1)
        {
            fprintf(stderr, "events: the %s script has date check %d %d times, not once; left alone\n", szName, n, nFound);
            return;
        }
    }
    const bool bOn = d3_mod_has("events", "UdderCowlamity") != 0;
    for (int n = 0; n < nChecks; n++)
    {
        memcpy(apFound[n], bOn ? &ptChecks[n].dwOpen : &ptChecks[n].dwGame, sizeof(uint32));
    }
    fprintf(stderr, "events: Udder Cowlamity (%s) %s\n", szName, bOn ? "open whatever the date" : "follows the date");
}

// Called from CustomLuaLoader (X/Server/LuaScript/LuaScript.cpp) before a script is loaded.
// A script changed stays changed until the game is started again.
void D3ModEventsScript(const ScriptDefinition * ptScriptDef)
{
    if (ptScriptDef->snoNameDynamic.snoGroup == CONDUCTOR_SNO)
    {
        const SNO snoConductor = ptScriptDef->snoNameDynamic.snoHandle;
        if (snoConductor == 436287)
        {
            sCowlamityScript(ptScriptDef, "Immortal Throne", sarThroneChecks,
                             sizeof(sarThroneChecks) / sizeof(sarThroneChecks[0]));
            return;
        }
        if (snoConductor == 449509)
        {
            sCowlamityScript(ptScriptDef, "throne braziers", sarBrazierChecks,
                             sizeof(sarBrazierChecks) / sizeof(sarBrazierChecks[0]));
            return;
        }
    }
    if (!d3_mod_has("events", "SecretAreas"))
    {
        return;
    }
    const SNO snoDevHell = 222710;   // Script dev_hell_percent
    const SNO snoQAWell = 230287;    // Script QA_well_percent
    const SNO sno = ptScriptDef->tHeader.snoHandle;
    if (sno != snoDevHell && sno != snoQAWell)
    {
        return;
    }
    // A Lua 5.1 number constant: type 3 (LUA_TNUMBER), then the double. Each script has
    // exactly one 0.0 (the chance); once it is 2.0 there is none, so loading again is a no-op.
    static const unsigned char kZero[9] = { 3, 0, 0, 0, 0, 0, 0, 0, 0 };
    unsigned char * pData = (unsigned char *)ptScriptDef->pCompiledData;
    const uint32 dwSize = ptScriptDef->serCompiledData.dwSize;
    unsigned char * pFound = NULL;
    int nFound = 0;
    for (uint32 i = 0; i + sizeof(kZero) <= dwSize; i++)
    {
        if (memcmp(pData + i, kZero, sizeof(kZero)) == 0)
        {
            pFound = pData + i;
            nFound++;
        }
    }
    if (nFound != 1)
    {
        if (nFound > 1)
        {
            fprintf(stderr, "events: script %d has %d zero constants; its chance is left alone\n", (int)sno, nFound);
        }
        return;
    }
    const double flChance = 2.0;
    memcpy(pFound + 1, &flChance, sizeof(flChance));
    fprintf(stderr, "events: %s now always keeps its entrance (in adventure mode)\n",
            sno == snoDevHell ? "Development Hell" : "the Quality Well");
}
