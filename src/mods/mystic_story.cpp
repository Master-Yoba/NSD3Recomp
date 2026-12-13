// Mystic in story order (qol item MysticStoryOrder, issue #391): in a story game
// (not adventure mode) the Mystic is not yet met before Act V.
//
// Since 2.x the game meets her much earlier: the script Mystic_Upgrade_Automatic unlocks her
// for the account once the quest range A1_MysticUnlock is reached (Act I, Cain rescued). That
// unlock is what puts her stall in every town, sends the "new artisan" notice and earns the
// "Acquire the Mystic" achievement. Before 2.x she was met in Act V, where the script
// Mystic_Unlock_Automatic still unlocks her once X1_WestmHub_MysticUnlock is reached.
//
// The game already has a "crafter not available here" rule: GetCraftLevel reads 0 (and
// SetCraftLevel writes nothing) for a crafter locked for the player's content, as the
// Jeweler is before Reaper of Souls. A crafter at level 0 has the empty stall (rank 0 idle,
// the client picks it from the level), no crafting menu, and a marker "hidden until unlocked"
// keeps her out of sight. With the tweak on, D3ModMysticStoryLocked says the Mystic is locked
// that way (ItemCrafting.cpp's sCrafterIsLockedForPlayerContentLevel, patched in by
// DecompSources.cmake) in Acts I to IV, and in Act V until her quest range is reached. The
// account's saved level is not changed, so an account that has her keeps her levels, and she
// is back as soon as the rule lets her be. SCrafterUnlock (also patched) skips the unlock, its
// notice and its achievement while she is locked, so the Act I script does nothing; the Act V
// script then unlocks her as before 2.x. SNPC.cpp hides the NPC by the same rule.
//
// It runs on the server and on the client (the client draws the stall), each against its own
// game data: the act and the quest progress are both synced to the client.
#include "X/Common/GameCommonData.h"
#include "X/Common/Definitions/QuestRangeDefinition.h"
#include "X/Common/SNO/SNOFiles.h"

BOOL D3ModMysticStoryLocked()
{
    if (!d3_mod_has("qol", "MysticStoryOrder") || GameIsOpenWorld())
    {
        return FALSE;
    }
    const Act eAct = GameGetCurrentAct();
    if (eAct >= ACT_1 && eAct < ACT_5)
    {
        return TRUE;
    }
    if (eAct == ACT_5)
    {
        static SNO s_snoUnlock = SNO_NONE;
        if (s_snoUnlock == SNO_NONE)
        {
            s_snoUnlock = SNOFileLookupGUID(QUESTRANGE_SNO, "X1_WestmHub_MysticUnlock");
        }
        return s_snoUnlock != SNO_NONE && !QuestRangeEvaluate(s_snoUnlock, NULL);
    }
    return FALSE;
}
