// Fix for a bug in the original game (issue 543): the cursed chest in Pandemonium Fortress
// level 2 never shows its objective, never finishes, and fades without a failure message.
// Players have reported it on PC and consoles since 2014.
//
// The chest is the timed "kill them fast" event x1_Event_SpeedKill_x1_leaperAngel_A (quest
// 370466), which only that level area lists. Its marker set starts the wrong conductor: 370451,
// x1_Event_SpeedKill_x1_Monstrosity_ScorpionBug_A, which belongs to the ScorpionBug event in the
// Act V bog's cave (x1_Catacombs_FakeEntrance_03). There is no leaperAngel conductor in the data.
// So the chest's monsters spawn (they're set on the chest itself), but the script tells the
// ScorpionBug quest that it started, waits for the ScorpionBug group to die, and when its timer
// runs out reports the ScorpionBug quest's failure. Quest 370466 never hears any of it.
//
// The conductor is shared with the real ScorpionBug event, so its data stays as it is. Instead,
// as a 370451 conductor attached to an actor in x1_fortress_level_02 starts, its event names are
// pointed at the leaperAngel quest (the globals Phase_0_Init has just set, which the later
// phases read) and its "group killed" listener waits for the leaperAngel group.
// Called from ScriptEventInitializeForConductorPhase (patches/X/Server/LuaScript/ScriptEvent.cpp).
#include "X/Common/ActorCommonData.h"
#include "X/Server/SWorld.h"
#include "X/Server/LuaScript/LuaScript.h"

#include <stdio.h>

static const SNO kD3FixScorpionBugConductor = 370451;
static const SNO kD3FixFortressLevel2World = 271235;     // x1_fortress_level_02
static const uint32 kD3FixScorpionBugGroup = 0xBF4FF7B2;
static const uint32 kD3FixLeaperAngelGroup = 0x2A01AC6D;

static bool sD3FixIsFortressChest(const ConductorInstance & tConductor)
{
    if (tConductor.snoConductor != kD3FixScorpionBugConductor || tConductor.eAttachType != SCRIPT_ATTACH_ACTOR)
    {
        return false;
    }
    ActorCommonData * ptACD = ACDTryToGet((ACDID)tConductor.idAttachment);
    if (ptACD == NULL)
    {
        return false;
    }
    SWorld * ptSWorld = SWorldTryToGet(ptACD->GetPlace().idSWorld);
    return ptSWorld != NULL && ptSWorld->tWCD.snoWorld == kD3FixFortressLevel2World;
}

void D3FixFortressCursedChestPhase(ConductorInstance & tConductor, int32 nPhase)
{
    if (nPhase != 0 || !sD3FixIsFortressChest(tConductor))
    {
        return;
    }
    static const char * const sarGlobals[][2] = {
        {"sEventStart", "Start_SpeedKill_x1_leaperAngel_A"},
        {"sEventEnd", "Success_SpeedKill_x1_leaperAngel_A"},
        {"sEventFail", "Fail_SpeedKill_x1_leaperAngel_A"},
        {"sEventSNO", "x1_Event_SpeedKill_x1_leaperAngel_A"},
    };
    lua_State * L = tConductor.ptConductorGlobalState;
    for (size_t i = 0; i < sizeof(sarGlobals) / sizeof(sarGlobals[0]); i++)
    {
        lua_pushstring(L, sarGlobals[i][1]);
        lua_setfield(L, LUA_GLOBALSINDEX, sarGlobals[i][0]);
    }
    fprintf(stderr, "fix: Pandemonium Fortress 2 cursed chest now reports to its own quest (issue 543)\n");
}

void D3FixFortressCursedChestFilters(const ConductorInstance & tConductor, ScriptEventType eEventType, ScriptEventFilters & tFilters)
{
    if (eEventType != EVENT_GROUP_KILLED || tFilters.nNumParams < 1 || tFilters.arParams[0].dwValue != kD3FixScorpionBugGroup ||
        !sD3FixIsFortressChest(tConductor))
    {
        return;
    }
    tFilters.arParams[0].dwValue = kD3FixLeaperAngelGroup;
    fprintf(stderr, "fix: Pandemonium Fortress 2 cursed chest waits for its own monsters (issue 543)\n");
}
