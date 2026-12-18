// Console bonus items (D3_MOD_BONUS_ITEMS): the rewards the consoles gave for a licence the port
// cannot check (a pre-order, a linked Battle.net account, an add-on, a promotion).
//
// The game's table (X/Common/Console/ConsoleLicenses.cpp, s_arConsoleLicenseItems) pairs each
// licence with a treasure class. When a hero joins, ConsoleUpdateBonusItems gives the treasure
// class's items once per hero for each licence held, and takes back the items of a revokable
// licence that is not. Console::DLCManager::GetLicenses (X/Client/Console/DLCManager.cpp) reports
// the licences: on the Switch, the add-on content found plus Necromancer, which the port always
// has. nn::aoc lists no add-on content here, so without this mod only the Switch's automatic
// bonus and the Necromancer's items arrive. A PlayStation dump's add-ons (the 30th anniversary
// items, the Prime Evil Collection, the Diablo II: Resurrected and Diablo IV pre-order items) and
// the PlayStation's own rewards never did.
//
// With the mod, GetLicenses also reports the licences below (DecompSources.cmake patches the call
// in). The audio-language add-ons and the cross-platform import licence are left out: one mounts
// add-on content the port does not have, the other makes every licence revokable.
//
// Each data set lacks the other console's treasure classes, though both hold the items in them:
// the PS4's has no Console_SwitchBonusItems or Console_SwitchPromoAmulet, the Switch's no
// Console_PS3PreorderItems, Console_PS3PromoItems or Console_SonyPromoItems. The game skips such
// an entry. With the mod, D3ModBonusItemsWithoutTreasureClass (called by ConsoleUpdateBonusItems,
// patches/X/Common/Console/ConsoleLicenses.cpp.patch) gives the entry's items by name instead,
// as the other console's treasure class lists them: to the same place, once per hero (the
// entry's licence bit), and not to seasonal heroes where the entry says so. An item the data
// lacks is skipped.
//
// The amiibo Legendary Portal Device's row and actor are in the PS4's data, but the files that
// make it work (its scan portal, powers and tutorial) are not, unless setup added the Switch-only
// content from the player's Switch copy (--switch-extras, tools/switch/switchextras.py, issue
// 345). Without them PS4 data holds the device back; the rest of the Switch bonus comes as usual.
// Once the files are there, the device comes on the hero's next join, once: a bit of the hero's
// accepted-licence bits no licence uses (kLateItemBit) records it.
#include "X/Common/Console/ConsoleLicenses.h"
#include "X/Common/ActorCommonData.h"
#include "X/Common/ActorInventory.h"
#include "X/Common/CosmeticItems.h"
#include "X/Common/Game.h"
#include "X/Common/GameBalance.h"
#include "X/Common/Items.h"
#include "X/Common/Player.h"
#include "X/Common/WorldPlace.h"
#include "X/Common/Attributes/FastAttribConstantsSwig.h"
#include "X/Common/Definitions/TreasureClassDefinition.h"
#include "X/Common/SNO/SNOFiles.h"
#include "X/Server/SCosmeticItems.h"
#include "X/Server/Loot/Loot.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

void LootGetSpecifierForSpecifiedItem(LootSpecifier & tSpecifier, const ItemSpecifierData & tSpecificItem, const SharedLooteeParams & tLooteeParams, const Player * ptPlayer, BOOL bTargetRandomClass);  // X/Server/Loot/Loot.cpp
void SGameStatsRecordLoot(ActorCommonData & tACDItem, LootContext eLootContext, const LooteeInfo * ptLootee);  // X/Server/SGameStats.cpp

static const uint32_t kBonusLicenses =
    (1u << LICENSE_LEGACY_PREORDER_BONUS) |       // Console_PS3PreorderItems
    (1u << LICENSE_LEGACY_SONY_PROMO) |           // Console_PS3PromoItems
    (1u << LICENSE_PREORDER_BONUS_ROS) |          // Console_PreorderItems (and 3 more hero slots)
    (1u << LICENSE_LINKED_BNET_ACCOUNT) |         // Console_LinkedBnetAccountItems (not seasonal)
    (1u << LICENSE_OVERWATCH_CE) |                // Console_OverwatchCEItems
    (1u << LICENSE_LINKED_BNET_ACCOUNT_SWITCH) |  // Console_SwitchPromoAmulet
    (1u << 26) |                                  // Console_BlizzConlinePromoItems (dlc.30anniversary)
    (1u << 27) |                                  // Console_PrimeEvilCollection
    (1u << 28) |                                  // Console_D2RPreorder
    (1u << 29);                                   // Console_D4Preorder

// The other console's treasure classes, as 2.7.7's data has them: each gives every item listed,
// one of each, with no affixes beyond the item's own. A promo item marked account bound in the
// treasure class is given account bound. An item naming an actor is given only once that actor
// is in the data.
struct BonusItem
{
    const char * szName;
    BOOL bAccountBound;
    const char * szNeedsActor;
};

struct BonusTreasureClass
{
    const char * szTreasureClass;
    BonusItem arItems[6];
};

static const BonusTreasureClass kBonusTreasureClasses[] = {
    // PlayStation (Switch data has none of these treasure classes).
    {"Console_PS3PreorderItems", {{"Cosmetic_Wings_Blue", FALSE}, {"Helm_console_promo", FALSE}}},
    {"Console_PS3PromoItems", {{"Cosmetic_Wings_Red", FALSE}, {"Gloves_ps3_promo", FALSE}, {"Shoulders_ps3_promo", FALSE},
                               {"Amulet_ps3_promo", FALSE}, {"Ring_ps3_promo", FALSE}}},
    {"Console_SonyPromoItems", {{"X1_PromoTransmogPlan_03", FALSE}}},
    // Switch (PS4 data has none of these).
    {"Console_SwitchBonusItems", {{"AmiiboPortalDevice", FALSE, "Amiibo_Scan_Portal"}, {"NX_Transmog_01", FALSE}, {"Cosmetic_Pet_Chicken", FALSE},
                                  {"P7_Cosmetic_Wings_Promo", FALSE}, {"Cosmetic_PortraitFrame_Triforce", FALSE}}},
    {"Console_SwitchPromoAmulet", {{"Unique_Neck_Promo_01_NX1", TRUE}}},
};

// The hero's accepted-licence bit that records the held-back item (the Portal Device) as given.
// Licences use bits 0 to 29.
static const uint64 kLateItemBit = uint64(1) << 63;

static BOOL sItemReady(const BonusItem & tItem)
{
    return !tItem.szNeedsActor || SNOFileLookupGUID(ACTOR_SNO, tItem.szNeedsActor) != SNO_NONE;
}

// Gives one item as LootGiveTreasureToPlayer (X/Server/Loot/Loot.cpp) gives a treasure class's.
static BOOL sGiveBonusItem(const LooteeInfo & tLootee, Player & tPlayer, ActorCommonData & tACDPlayer, const BonusItem & tItem, BOOL bSendToStash)
{
    const GBID gbidItem = StringToGBID(tItem.szName);
    if (gbidItem == GBID_NONE || gbidItem == INVALID_GBID || !GBIDExists(gbidItem, GB_ITEMS))
    {
        return FALSE;
    }
    // ItemSpecifierData's constructor and Init() have no body in the decomp, so it is filled in by hand.
    alignas(ItemSpecifierData) unsigned char abSpecific[sizeof(ItemSpecifierData)];
    memset(abSpecific, 0, sizeof(abSpecific));
    ItemSpecifierData & tSpecific = *reinterpret_cast<ItemSpecifierData *>(abSpecific);
    tSpecific.gbidItem = gbidItem;
    for (int32 i = 0; i < MAX_SPECIFIED_ITEM_AFFIXES; ++i)
    {
        tSpecific.gbidAffixes[i] = GBID_NONE;
    }
    tSpecific.bAccountBound = tItem.bAccountBound;

    LootSpecifierArray arSpecifiers;
    LootSpecifier & tSpecifier = arSpecifiers.AppendElement_Tracked();
    LootGetSpecifierForSpecifiedItem(tSpecifier, tSpecific, tLootee.tLooteeParams, &tPlayer, FALSE);
    tSpecifier.fAutoIdentify = TRUE;
    const ACDID idACDItem = LootCreateItem(tSpecifier, cgplaceNull, NULL);
    if (idACDItem == ACDID_INVALID)
    {
        return FALSE;
    }
    ActorCommonData & tACDItem = ACDGet(idACDItem);
    tACDItem.SetAssignedHeroID(&tPlayer);
    if (ItemIsCosmeticItem(gbidItem))
    {
        const CosmeticItemType eType = CosmeticItems_GetCosmeticItemTypeFromGBID(gbidItem);
        if (eType == COSMETIC_ITEM_PET)
        {
            SCosmeticItems_LearnPet(tACDPlayer.id, gbidItem, false);
        }
        else if (eType == COSMETIC_ITEM_WINGS || eType == COSMETIC_ITEM_PENNANT || eType == COSMETIC_ITEM_FRAME)
        {
            SCosmeticItems_LearnCosmeticItem(tACDPlayer.id, gbidItem, eType, false);
        }
        return TRUE;
    }
    tACDItem.AttributesSetInt(ATTRIBUTE_CONSOLE_PROMO_ITEM, TRUE);
    SGameStatsRecordLoot(tACDItem, (LootContext)0, &tLootee);
    SACDInventoryPickupOrSpillOntoGround(tACDPlayer, tACDItem, bSendToStash, NULL, TRUE);
    return TRUE;
}

// Called by ConsoleUpdateBonusItems for a licence entry whose treasure class the data lacks. FALSE
// leaves the entry to the game (it clears the entry's licence bit and goes on): only for an
// entry this mod doesn't know. For one it knows, with the mod off, the bit is kept and nothing is
// given, so turning the mod off and on again doesn't give the items twice.
BOOL D3ModBonusItemsWithoutTreasureClass(Player & tPlayer, ActorCommonData & tACDPlayer, const LooteeInfo & tLootee,
                                         const char * szTreasureClass, int32 nLicense, BOOL bLicensed, BOOL bSendToStash, BOOL bExcludeSeasonal)
{
    const BonusTreasureClass * ptClass = NULL;
    for (const BonusTreasureClass & tClass : kBonusTreasureClasses)
    {
        if (strcmp(tClass.szTreasureClass, szTreasureClass) == 0)
        {
            ptClass = &tClass;
        }
    }
    if (!ptClass)
    {
        return FALSE;
    }
    if (!d3_mod_on("bonus_items"))
    {
        // Nothing is given, but the hero's licence bit stays: if the game cleared it here, the
        // items this mod gave earlier would be given a second time once the mod is back on.
        return TRUE;
    }
    const uint64 uBit = uint64(1) << nLicense;
    if (!bLicensed || (bExcludeSeasonal && GameIsSeasonal()))
    {
        return TRUE;
    }
    if (tPlayer.uAcceptedLicenseBitsHero & uBit)
    {
        // Given before: only a held-back item whose files have arrived since.
        for (const BonusItem & tItem : ptClass->arItems)
        {
            if (tItem.szName && tItem.szNeedsActor && !(tPlayer.uAcceptedLicenseBitsHero & kLateItemBit) && sItemReady(tItem) &&
                sGiveBonusItem(tLootee, tPlayer, tACDPlayer, tItem, bSendToStash))
            {
                tPlayer.uAcceptedLicenseBitsHero |= kLateItemBit;
                fprintf(stderr, "bonus items: %s given (its files are here now)\n", tItem.szName);
            }
        }
        return TRUE;
    }
    int32 nGiven = 0;
    for (const BonusItem & tItem : ptClass->arItems)
    {
        if (!tItem.szName)
        {
            continue;
        }
        if (!sItemReady(tItem))
        {
            fprintf(stderr, "bonus items: %s held back until this data has %s (setup's Switch-only content)\n", tItem.szName, tItem.szNeedsActor);
            continue;
        }
        if (sGiveBonusItem(tLootee, tPlayer, tACDPlayer, tItem, bSendToStash))
        {
            ++nGiven;
            if (tItem.szNeedsActor)
            {
                tPlayer.uAcceptedLicenseBitsHero |= kLateItemBit;
            }
        }
    }
    tPlayer.uAcceptedLicenseBitsHero |= uBit;
    fprintf(stderr, "bonus items: %s given by name (%d items)\n", szTreasureClass, nGiven);
    return TRUE;
}

// Called by DLCManager.cpp's GetLicenses (patched in by DecompSources.cmake).
uint32_t D3ModBonusLicenses()
{
    return d3_mod_on("bonus_items") ? kBonusLicenses : 0;
}

// DLCManager.cpp's hook sits inside namespace Console::DLCManager, so its declaration names this one.
namespace Console { namespace DLCManager {
uint32_t D3ModBonusLicenses()
{
    return ::D3ModBonusLicenses();
}
}}  // namespace Console::DLCManager
