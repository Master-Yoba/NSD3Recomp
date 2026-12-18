// Kanai's Cube powers for a converted hero (setting season_convert, issue #463).
//
// The powers extracted into the cube are kept per side of the account, with the crafters
// (partition crafter_data, extracted_legendaries_data). A hero converted from non-seasonal to
// seasonal therefore saw the seasonal side's list, usually empty, and its cube looked wiped.
// Nothing was lost (the old side keeps its list), but the hero couldn't use its powers.
//
// So the conversion (src/mods/season_convert.inc) calls D3ModSeasonConvertCarryCube before it
// saves: every power the hero's old side has extracted is added to the new side's list. It only
// adds, never removes, so converting back and forth can't lose a power, and the season-end move
// (AccountMigration.cpp) merges the lists the same way.
//
// The cube itself is unlocked per side too (the Horadrim crafter's level above 0, crafter_data
// entry CRAFTER_TYPE_HORADRIM), so without it the new side has no cube in town to use the powers
// with. When the old side has it unlocked, the new side gets at least the same level.
#include "BlizzardCore/Include/Blizzard/Types.h"
#include "X/Common/Crafting/ItemCrafting.h"
#include "X/Common/Crafting/ItemCraftingSwig.h"
#include "X/Common/Partition.h"
#include "X/Common/Protobuf/Account.pb.h"

#include <stdio.h>

namespace {

D3::Account::AccountPartition * sPartition(D3::Account::SavedDefinition & tAccount, int nId)
{
    for (D3::Account::AccountPartition & tPartition : *tAccount.mutable_partitions())
    {
        if ((int)tPartition.partition_id() == nId)
        {
            return &tPartition;
        }
    }
    return NULL;
}

}  // namespace

// Adds the cube powers of the hero's old side to its new side and unlocks the cube there if the
// old side has it. Returns how many powers were added, or -1 when the account has no partition
// for one of the sides; *pbUnlocked says whether the cube was unlocked on the new side.
int D3ModSeasonConvertCarryCube(D3::Account::SavedDefinition & tAccount, bool bHardcore, bool bSolo, bool bToSeasonal, bool * pbUnlocked)
{
    *pbUnlocked = false;
    // A Solo Self-Found hero plays from its own seasonal partition while it is seasonal.
    const int nFrom = (int)GetPartition(bHardcore, !bToSeasonal, bSolo && !bToSeasonal);
    const int nTo = (int)GetPartition(bHardcore, bToSeasonal, bSolo && bToSeasonal);
    D3::Account::AccountPartition * ptFrom = sPartition(tAccount, nFrom);
    D3::Account::AccountPartition * ptTo = sPartition(tAccount, nTo);
    if (!ptFrom || !ptTo)
    {
        fprintf(stderr, "season convert: no account partition %d or %d for the cube powers\n", nFrom, nTo);
        return -1;
    }
    if (!ptFrom->has_crafter_data())
    {
        return 0;
    }

    const int nCube = CRAFTER_TYPE_HORADRIM;
    const int32 nFromLevel = ptFrom->crafter_data().crafter_data_size() > nCube ? ptFrom->crafter_data().crafter_data(nCube).level() : 0;
    if (nFromLevel > 0)
    {
        D3::ItemCrafting::CrafterSavedData & tToCrafters = *ptTo->mutable_crafter_data();
        while (tToCrafters.crafter_data_size() <= nCube)
        {
            tToCrafters.add_crafter_data();
        }
        D3::ItemCrafting::CrafterData & tToCube = *tToCrafters.mutable_crafter_data(nCube);
        if (tToCube.level() <= 0)
        {
            tToCube.set_level(nFromLevel);
            *pbUnlocked = true;
            fprintf(stderr, "season convert: Kanai's Cube unlocked on partition %d (level %d)\n", nTo, (int)nFromLevel);
        }
    }

    if (!ptFrom->crafter_data().has_extracted_legendaries_data())
    {
        return 0;
    }

    ExtractedLegendariesData tFrom;
    ExtractedLegendariesData tTo;
    tFrom.Import(ptFrom->crafter_data().extracted_legendaries_data());
    if (ptTo->has_crafter_data() && ptTo->crafter_data().has_extracted_legendaries_data())
    {
        tTo.Import(ptTo->crafter_data().extracted_legendaries_data());
    }
    const int32 nMax = (int32)(sizeof(tTo.gbidExtractedLegendaries) / sizeof(tTo.gbidExtractedLegendaries[0]));
    int nAdded = 0;
    for (int32 i = 0; i < tFrom.nExtractedLegendariesCount && tTo.nExtractedLegendariesCount < nMax; i++)
    {
        const GBID gbid = tFrom.gbidExtractedLegendaries[i];
        if (gbid == GBID_NONE || tTo.Contains(gbid))
        {
            continue;
        }
        tTo.gbidExtractedLegendaries[tTo.nExtractedLegendariesCount++] = gbid;
        nAdded++;
    }
    if (nAdded > 0)
    {
        tTo.Export(*ptTo->mutable_crafter_data()->mutable_extracted_legendaries_data());
    }
    fprintf(stderr, "season convert: cube powers %d on partition %d, %d added to partition %d (now %d)\n",
            tFrom.nExtractedLegendariesCount, nFrom, nAdded, nTo, tTo.nExtractedLegendariesCount);
    return nAdded;
}
