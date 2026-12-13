// Other editions' cosmetics (D3_MOD_EDITION_COSMETICS): the wings, pets and portrait frames each
// console edition kept for itself.
//
// A cosmetic is known once its item is used (SCosmeticItems_LearnCosmeticItem and
// SCosmeticItems_LearnPet, X/Server/SCosmeticItems.cpp); the account keeps the list
// (CosmeticItemData) and the cosmetics page offers every known one. The other editions' rewards
// are still in the item table, but nothing in this edition's licence table gives them. When a
// hero joins a game, D3ModEditionCosmeticsOnJoin learns the ones below that the data holds, as
// using their items would. An item the data lacks, or one whose effect, pet or frame image is
// missing, is skipped (the learn functions check). Turning the mod off does not take them back.
//
// D3_DUMP_COSMETICS=1 logs every cosmetic item in the data and the treasure classes that give it.
#include "X/Common/CosmeticItems.h"
#include "X/Common/GameBalance.h"
#include "X/Common/Items.h"
#include "X/Common/Player.h"
#include "X/Common/Definitions/ConditionDefinition.h"
#include "X/Common/Definitions/GameBalanceDefinition.h"
#include "X/Common/Definitions/MonsterDefinition.h"
#include "X/Common/Definitions/TreasureClassDefinition.h"
#include "X/Common/SNO/SNOFiles.h"
#include "X/Common/SNO/SNOName.h"
#include "X/Common/SNO/SNOTOC.h"
#include "X/Server/SCosmeticItems.h"

BOOL SItemCrafting_TryUnlockTransmog(GBID gbidTransmog, Player & tPlayer, BOOL bMustBeInInventory, BOOL bSendFullUpdate);  // X/Server/Crafting/SItemCrafting.cpp
void SItemCrafting_SendPlayerTransmogInfo(const Player & tPlayer, const BOOL bInitialInfo);  // X/Server/Crafting/SItemCrafting.cpp

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Cosmetics, by their item table name, that this copy's rewards may not give. Both data sets hold
// all of them; the Switch's bonus treasure class (Console_SwitchBonusItems) gives the first three,
// the PlayStation's (Console_PS3PreorderItems, Console_PS3PromoItems) the wings.
static const char * const kEditionCosmetics[] = {
    "P7_Cosmetic_Wings_Promo",          // Switch: Echoes of the Mask wings
    "Cosmetic_Pet_Chicken",             // Switch: the Cucco pet
    "Cosmetic_PortraitFrame_Triforce",  // Switch: the Triforce portrait frame
    "Cosmetic_Wings_Blue",              // PlayStation 3 pre-order wings (only PS4 data gives them)
    "Cosmetic_Wings_Red",               // PlayStation 3 promo wings (no licence row gives them)
    nullptr,
};

// Transmog appearances, by item name: the Switch's Ganondorf armour.
static const char * const kEditionTransmogs[] = {
    "p7_Helm_promo_01",
    "p7_shoulderPads_promo_01",
    "p7_chestArmor_promo_01",
    "p7_Gloves_promo_01",
    "p7_pants_promo_01",
    "p7_boots_promo_01",
    nullptr,
};

static void sDumpCosmetics()
{
    static bool s_bDumped = false;
    const char * szDump = getenv("D3_DUMP_COSMETICS");
    if (s_bDumped || !szDump || !*szDump || *szDump == '0')
    {
        return;
    }
    s_bDumped = true;

    static const char * const kTypes[] = {"none", "wings", "pennant", "pet", "frame"};
    GBHandleList listItems(GBGetHandlePool());
    GBEnumerate(GB_ITEMS, listItems);
    int32 nCount = 0;
    for (POS pos = listItems.GetHeadPosition(); pos;)
    {
        const GBID gbid = listItems.GetNext(pos).gbid;
        const CosmeticItemType eType = CosmeticItems_GetCosmeticItemTypeFromGBID(gbid);
        if (eType <= COSMETIC_ITEM_INVALID || eType >= COSMETIC_ITEM_COUNT)
        {
            continue;
        }
        ScopedItemDefinitionLockR pdef(gbid);
        fprintf(stderr, "cosmetics: item %s %d %s actor=%d effect=%d frame=%d\n", kTypes[eType], gbid,
                GBIDToString(gbid, GB_ITEMS, FALSE).str(), pdef ? (int)pdef->snoActor : -1,
                pdef ? (int)pdef->snoMainEffect : -1, pdef ? (int)(pdef->hPortraitFrame != 0) : -1);
        ++nCount;
    }
    fprintf(stderr, "cosmetics: %d cosmetic items\n", nCount);

    PooledSNONameList listTCs(GetSnoNameListPool());
    SNOFileEnumerateSNOsForGroup(52, &listTCs);
    for (POS pos = listTCs.GetHeadPosition(); pos;)
    {
        const SNOName snoName = listTCs.GetNext(pos);
        ScopedTreasureClassDefinitionLockR pdefTC(snoName.snoHandle);
        if (!pdefTC)
        {
            continue;
        }
        // Treasure class names come back as their hashes (FNV-1a 64 of "treasureclass\\" and the
        // lower-case name).
        const CRefString strTC = SNOToString(snoName, FALSE);
        for (int32 n = 0; n < pdefTC->nModifierCount; ++n)
        {
            const GBID gbid = pdefTC->ptModifierList[n].tSpecificItem.gbidItem;
            if (ItemIsCosmeticItem(gbid))
            {
                fprintf(stderr, "cosmetics: tc %s gives %s\n", strTC.str(), GBIDToString(gbid, GB_ITEMS, FALSE).str());
            }
        }
    }
}

// D3_DUMP_ITEMS=1 logs every item in the item table (for finding event items such as gifts),
// and every treasure class entry that names an item whose name holds "gift", "holiday" or "coal".
static bool sNameMatches(const char * sz)
{
    static const char * const kWords[] = {"gift", "holiday", "coal", "mediocr", "present", "xmas", nullptr};
    char szLower[256];
    int32 i = 0;
    for (; sz[i] && i < 255; ++i)
    {
        szLower[i] = (char)((sz[i] >= 'A' && sz[i] <= 'Z') ? sz[i] + 32 : sz[i]);
    }
    szLower[i] = 0;
    for (const char * const * p = kWords; *p; ++p)
    {
        if (strstr(szLower, *p))
        {
            return true;
        }
    }
    return false;
}

// Prints one treasure class's entries, with each entry's condition, and the classes under it.
static void sDumpTC(SNO snoTC, int32 nDepth)
{
    ScopedTreasureClassDefinitionLockR pdefTC(snoTC);
    if (!pdefTC || nDepth > 3)
    {
        return;
    }
    fprintf(stderr, "items: %*stc %d choose=%d nodrop=%.3f (%d entries)\n", nDepth * 2, "", (int)snoTC,
            (int)pdefTC->eChooseType, pdefTC->flNoDrop, pdefTC->nModifierCount);
    for (int32 n = 0; n < pdefTC->nModifierCount; ++n)
    {
        const LootDropModifier & t = pdefTC->ptModifierList[n];
        const GBID gbid = t.tSpecificItem.gbidItem;
        fprintf(stderr, "items: %*s  [%d] type=%d sub=%d chance=%.4f weight=%d qty=%d+%d cond=%d label=%d/%d boss=%d item=%s\n",
                nDepth * 2, "", n, (int)t.eDropType, (int)t.snoSubTreasureClass, t.flChance, t.nWeight, t.nQuantity,
                t.nQuantityDelta, (int)t.snoCondition, t.nItemLabel, t.nItemLabel2, t.bBossSpecificDrop,
                gbid != GBID_NONE && gbid != INVALID_GBID ? GBIDToString(gbid, GB_ITEMS, FALSE).str() : "-");
        if (t.snoCondition != SNO_NONE)
        {
            const unsigned char * p = (const unsigned char *)gptGroupDefCondition->LockR(t.snoCondition, FALSE);
            if (p)
            {
                const int32 * pi = (const int32 *)p;
                fprintf(stderr, "items: %*s    cond: lvl %d-%d lootee %d-%d handicap %d-%d tiered %d-%d act %d-%d normal/champ/rare/unique/boss %d%d%d%d%d dblgob %d acct %d\n",
                        nDepth * 2, "", pi[0xc4 / 4], pi[0xc8 / 4], pi[0xcc / 4], pi[0xd0 / 4], pi[0xd4 / 4], pi[0xd8 / 4],
                        pi[0xdc / 4], pi[0xe0 / 4], pi[0xe8 / 4], pi[0xec / 4], pi[0x148 / 4], pi[0x14c / 4], pi[0x150 / 4],
                        pi[0x154 / 4], pi[0x158 / 4], pi[0x168 / 4], pi[0x4cc / 4]);
                for (int32 k = 0; k < 3; ++k)
                {
                    const char * szGame = (const char *)p + 0x1a8 + k * 0x80;
                    const char * szPlayer = (const char *)p + 0x328 + k * 0x80;
                    const int32 * pBuff = (const int32 *)(p + 0x4a8 + k * 0xc);
                    if (szGame[0] || szPlayer[0] || (pBuff[0] != 0 && pBuff[0] != -1))
                    {
                        fprintf(stderr, "items: %*s    cond: gameflag '%.127s' playerflag '%.127s' buff %d/%d/%d\n", nDepth * 2, "",
                                szGame, szPlayer, pBuff[0], pBuff[1], pBuff[2]);
                    }
                }
                for (int32 k = 0; k < 15; ++k)
                {
                    const int32 snoMonster = pi[0x16c / 4 + k];
                    if (snoMonster != 0 && snoMonster != -1)
                    {
                        fprintf(stderr, "items: %*s    cond: monster %d\n", nDepth * 2, "", snoMonster);
                    }
                }
                gptGroupDefCondition->UnlockR((void *&)p);
            }
        }
        if (t.eDropType == LDT_TREASURECLASS && t.snoSubTreasureClass != SNO_NONE && t.snoSubTreasureClass != snoTC)
        {
            sDumpTC(t.snoSubTreasureClass, nDepth + 1);
        }
    }
}

static void sDumpItems()
{
    static bool s_bDumped = false;
    const char * szDump = getenv("D3_DUMP_ITEMS");
    if (s_bDumped || !szDump || !*szDump || *szDump == '0')
    {
        return;
    }
    s_bDumped = true;
    GBHandleList listItems(GBGetHandlePool());
    GBEnumerate(GB_ITEMS, listItems);
    int32 nCount = 0;
    for (POS pos = listItems.GetHeadPosition(); pos;)
    {
        const GBID gbid = listItems.GetNext(pos).gbid;
        ScopedItemDefinitionLockR pdef(gbid);
        const CRefString str = GBIDToString(gbid, GB_ITEMS, FALSE);
        fprintf(stderr, "items: %d %s actor=%d%s\n", gbid, str.str(), pdef ? (int)pdef->snoActor : -1,
                sNameMatches(str.str()) ? " MATCH" : "");
        if (pdef && sNameMatches(str.str()))
        {
            fprintf(stderr, "items:   random tc %d flags 0x%x use %d salvage tc %d/%d/%d itemtype %d\n", (int)pdef->snoRandomItemTreasureClass,
                    (unsigned)pdef->dwFlags, (int)ItemGetUseType(gbid), (int)pdef->snoSalvageTreasureClassNormal,
                    (int)pdef->snoSalvageTreasureClassMagic, (int)pdef->snoSalvageTreasureClassRare,
                    (int)pdef->gbidItemType);
            if (pdef->snoSalvageTreasureClassNormal != SNO_NONE)
            {
                sDumpTC(pdef->snoSalvageTreasureClassNormal, 1);
            }
            if (pdef->snoRandomItemTreasureClass != SNO_NONE)
            {
                sDumpTC(pdef->snoRandomItemTreasureClass, 1);
            }
        }
        ++nCount;
    }
    fprintf(stderr, "items: %d items\n", nCount);
    SNO arMatched[64];
    int32 nMatched = 0;
    PooledSNONameList listTCs(GetSnoNameListPool());
    SNOFileEnumerateSNOsForGroup(52, &listTCs);
    for (POS pos = listTCs.GetHeadPosition(); pos;)
    {
        const SNOName snoName = listTCs.GetNext(pos);
        ScopedTreasureClassDefinitionLockR pdefTC(snoName.snoHandle);
        if (!pdefTC)
        {
            continue;
        }
        bool bMatch = false;
        for (int32 n = 0; n < pdefTC->nModifierCount && !bMatch; ++n)
        {
            const GBID gbid = pdefTC->ptModifierList[n].tSpecificItem.gbidItem;
            bMatch = gbid != GBID_NONE && gbid != INVALID_GBID && sNameMatches(GBIDToString(gbid, GB_ITEMS, FALSE).str());
        }
        if (!bMatch)
        {
            continue;
        }
        sDumpTC(snoName.snoHandle, 0);
        if (nMatched < 16)
        {
            arMatched[nMatched++] = snoName.snoHandle;
        }
    }
    // Monsters whose treasure classes are these, and every treasure goblin's.
    PooledSNONameList listMonsters(GetSnoNameListPool());
    SNOFileEnumerateSNOsForGroup(MONSTER_SNO, &listMonsters);
    for (POS pos = listMonsters.GetHeadPosition(); pos;)
    {
        const SNOName snoName = listMonsters.GetNext(pos);
        ScopedMonsterDefinitionLockR pdefMonster(snoName.snoHandle);
        if (!pdefMonster)
        {
            continue;
        }
        const SNO arTC[5] = {pdefMonster->snoTreasureClassFirstKill, pdefMonster->snoTreasureClass, pdefMonster->snoTreasureClassRare,
                             pdefMonster->snoTreasureClassChampion, pdefMonster->snoTreasureClassChampionLight};
        bool bShow = (int)pdefMonster->eMonsterFamily == 11;
        for (int32 k = 0; k < 5 && !bShow; ++k)
        {
            for (int32 m = 0; m < nMatched && !bShow; ++m)
            {
                bShow = arTC[k] == arMatched[m];
            }
        }
        if (bShow)
        {
            fprintf(stderr, "items: monster %d %s family %d tcs %d %d %d %d %d\n", (int)snoName.snoHandle, SNOToString(snoName, FALSE).str(),
                    (int)pdefMonster->eMonsterFamily, (int)arTC[0], (int)arTC[1], (int)arTC[2], (int)arTC[3], (int)arTC[4]);
        }
    }
    // Two rounds of "which classes lead to these", to see what drops them (goblins, rift guardians).
    for (int32 nRound = 0; nRound < 2; ++nRound)
    {
        const int32 nStart = nMatched;
        for (POS pos = listTCs.GetHeadPosition(); pos;)
        {
            const SNOName snoName = listTCs.GetNext(pos);
            ScopedTreasureClassDefinitionLockR pdefTC(snoName.snoHandle);
            if (!pdefTC)
            {
                continue;
            }
            for (int32 n = 0; n < pdefTC->nModifierCount; ++n)
            {
                const SNO snoSub = pdefTC->ptModifierList[n].snoSubTreasureClass;
                for (int32 k = 0; k < nStart; ++k)
                {
                    if (snoSub == arMatched[k] && snoSub != snoName.snoHandle)
                    {
                        fprintf(stderr, "items: parent tc %d %s [%d] -> %d (cond %d chance %.4f)\n", (int)snoName.snoHandle,
                                SNOToString(snoName, FALSE).str(), n, (int)snoSub, (int)pdefTC->ptModifierList[n].snoCondition,
                                pdefTC->ptModifierList[n].flChance);
                        if (nMatched < 64)
                        {
                            arMatched[nMatched++] = snoName.snoHandle;
                        }
                    }
                }
            }
        }
    }
}

// Called by SHero.cpp once a hero's console bonus items are checked (patched in by
// DecompSources.cmake).
void D3ModEditionCosmeticsOnJoin(Player & tPlayer)
{
    sDumpCosmetics();
    sDumpItems();
    if (!d3_mod_on("edition_cosmetics"))
    {
        return;
    }
    for (const char * const * pszName = kEditionCosmetics; *pszName; ++pszName)
    {
        const GBID gbid = StringToGBID(*pszName);
        if (gbid == GBID_NONE || gbid == INVALID_GBID || !GBIDExists(gbid, GB_ITEMS))
        {
            continue;
        }
        const CosmeticItemType eType = CosmeticItems_GetCosmeticItemTypeFromGBID(gbid);
        if (eType == COSMETIC_ITEM_INVALID || CosmeticItems_KnownByPlayer(tPlayer, gbid))
        {
            continue;
        }
        const BOOL bLearned = eType == COSMETIC_ITEM_PET
            ? SCosmeticItems_LearnPet(tPlayer.idPlayerACD, gbid, false)
            : SCosmeticItems_LearnCosmeticItem(tPlayer.idPlayerACD, gbid, eType, false);
        fprintf(stderr, "edition cosmetics: %s %s\n", *pszName, bLearned ? "learned" : "skipped");
    }
    int32 nTransmogs = 0;
    for (const char * const * pszName = kEditionTransmogs; *pszName; ++pszName)
    {
        const GBID gbid = StringToGBID(*pszName);
        if (gbid != GBID_NONE && gbid != INVALID_GBID && GBIDExists(gbid, GB_ITEMS) &&
            SItemCrafting_TryUnlockTransmog(gbid, tPlayer, FALSE, FALSE))
        {
            ++nTransmogs;
        }
    }
    if (nTransmogs > 0)
    {
        SItemCrafting_SendPlayerTransmogInfo(tPlayer, FALSE);
        fprintf(stderr, "edition cosmetics: %d transmog appearances unlocked\n", nTransmogs);
    }
}

// SHero.cpp's hook sits inside namespace SHero, so its declaration names this one.
namespace SHero {
void D3ModEditionCosmeticsOnJoin(Player & tPlayer)
{
    ::D3ModEditionCosmeticsOnJoin(tPlayer);
}
}  // namespace SHero
