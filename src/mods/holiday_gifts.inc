// Holiday Gifts (events HolidayGifts, issue 366), appended to X/Server/Loot/Loot.cpp.
//
// Blizzard's "Hellish Holiday" event (December 2022 to February 2023, Season 27 on PC): treasure
// goblins dropped a Holiday Gift about one time in 15 and Greater Rift Guardians about one time
// in 2. Both data sets still hold the gift (item HolidayGift): using it gives 1 to 10 of each
// crafting material, 5 of each bounty material and one pick from its prize table (a transmog,
// one of 20 pets, one of two wings, blood shards, a novelty orb (likely the event's Coal) or the
// Sword of Mediocrity; the game's one-of rules skip pets and wings the hero already has). The gift is a treasure bag (use type 61, its salvage treasure class 488094), so
// the game opens it with no help. Only the drop is missing: the gift's entries in the goblin and
// rift guardian treasure classes (51067, 384281) are at a chance of 0, and Blizzard's servers
// switched them on. They only covered some goblins, so instead of changing those entries the
// mod rolls for a gift on every treasure goblin and Greater Rift Guardian a hero loots, and adds
// it to that hero's drop through the game's own specific-item path.
//
// Called from LootDropLoot once per looting hero, after the drop is chosen.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
SNO ActorGetMonsterSNO(const SNO snoActor);       // X/Common/Definitions/ActorDefinition.h
BOOL ACDIsLootRunBoss(const ActorCommonData & tACD);  // X/Common/ActorCommonData.cpp

void D3ModHolidayGifts(const LooteeInfo & tLootee, const ActorCommonData & tACDLootee, const ACDID idACDLooter,
                       LootSpecifierArray & arSpecifiers, int32 nLocalEligiblePlayers)
{
    if (!d3_mod_has("events", "HolidayGifts") || !tACDLootee.IsMonster() || !ACDIsPlayer(idACDLooter))
    {
        return;
    }
    static const float kGoblinChance = 1.0f / 15.0f;
    static const float kGuardianChance = 0.5f;
    float flChance = 0.0f;
    const char * szFrom = NULL;
    const SNO snoMonster = ActorGetMonsterSNO(tACDLootee.snoActor);
    if (snoMonster != SNO_NONE)
    {
        ScopedMonsterDefinitionLockR pdefMonster(snoMonster);
        if (pdefMonster && (int32)pdefMonster->eMonsterFamily == 11)  // MF_TREASURE_GOBLIN
        {
            flChance = kGoblinChance;
            szFrom = "treasure goblin";
        }
    }
    if (flChance == 0.0f && tLootee.tLooteeParams.nTieredLootRunLevel > 0 && ACDIsLootRunBoss(tACDLootee))
    {
        flChance = kGuardianChance;
        szFrom = "rift guardian";
    }
    // D3_HOLIDAY_GIFT_TEST=1: every monster a hero loots drops a gift (for testing).
    static const int s_nTest = getenv("D3_HOLIDAY_GIFT_TEST") && *getenv("D3_HOLIDAY_GIFT_TEST") == '1';
    if (s_nTest)
    {
        flChance = 1.0f;
        szFrom = szFrom ? szFrom : "monster (test)";
    }
    if (flChance == 0.0f)
    {
        return;
    }
    static GBID s_gbidGift = GBID_NONE;
    if (s_gbidGift == GBID_NONE)
    {
        s_gbidGift = StringToGBID("HolidayGift");
    }
    if (s_gbidGift == GBID_NONE || s_gbidGift == INVALID_GBID || !GBIDExists(s_gbidGift, GB_ITEMS))
    {
        return;
    }
    const float flRoll = RandFloat_Internal(SGameGlobalsGet().rng);
    if (flRoll >= flChance)
    {
        return;
    }
    // ItemSpecifierData's constructor and Init() have no body in the decomp, so the modifier is
    // built in raw storage and its specific item filled in by hand.
    alignas(LootDropModifier) unsigned char abGift[sizeof(LootDropModifier)];
    memset(abGift, 0, sizeof(abGift));
    LootDropModifier & tGift = *reinterpret_cast<LootDropModifier *>(abGift);
    tGift.eDropType = LDT_ITEM;
    tGift.snoSubTreasureClass = SNO_NONE;
    tGift.flChance = 1.0f;
    tGift.gbidQualityClass = GBID_NONE;
    tGift.nItemLabel = -1;
    tGift.nItemLabel2 = -1;
    tGift.snoCondition = SNO_NONE;
    for (int32 i = 0; i < MAX_SPECIFIED_ITEM_AFFIXES; ++i)
    {
        tGift.tSpecificItem.gbidAffixes[i] = GBID_NONE;
    }
    tGift.tSpecificItem.gbidItem = s_gbidGift;
    tGift.nQuantity = 1;
    tGift.flGoldMultiplier = 1.0f;
    XStringArray tTCStack;
    const BOOL bAdded = sGetSpecifiersFromModifier(tLootee, idACDLooter, tGift, GBID_NONE, tLootee.snoTreasureClass, arSpecifiers,
                                                   tTCStack, nLocalEligiblePlayers, NULL);
    fprintf(stderr, "events: holiday gift from a %s%s\n", szFrom, bAdded ? "" : " (not added)");
}
