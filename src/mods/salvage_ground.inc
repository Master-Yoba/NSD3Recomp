// Included at the end of the decomp's X/Server/Crafting/SSalvage.cpp (its patch), so it can use
// that file's static sSalvageItemInternal. Auto salvage off the ground (issue 392): see the patch.
BOOL D3ModSalvageFromGround(Player & tPlayer, ActorCommonData & tACDItem)
{
    ActorCommonData * ptACDPlayer = ACDTryToGet(tPlayer.idPlayerACD);
    if (ptACDPlayer == NULL || !tACDItem.IsItem() || !tACDItem.IsInWorld())
    {
        return FALSE;
    }
    {
        ScopedItemDefinitionLockR pdefItem(tACDItem.hGB.gbid);
        if (!pdefItem || !(pdefItem->dwFlags & (1 << ITEM_CAN_SALVAGE)))
        {
            return FALSE;
        }
    }
    if (SalvageCommon::GetTreasureClass(tACDItem) == SNO_NONE || tACDItem.AttributesGetInt(ATTRIBUTE_IS_VENDOR_BOUGHT))
    {
        return FALSE;
    }
    SGameStatsPlayerCounterIncrement(&tPlayer, STAT_COUNTER_PLAYER_ITEM_SALVAGED, tACDItem.hGB.gbid, ItemGetStatsDataKey(tACDItem), 1.0f);
    BOOL bReturnedGems = FALSE;
    SalvageResultsMessage tResultsMessage;
    tResultsMessage.gbidOriginalItem = tACDItem.hGB.gbid;
    tResultsMessage.eIQLOriginalItem = ItemGetDisplayedQualityLevel(tACDItem);
    tResultsMessage.nMaterialsResults = 0;
    tResultsMessage.unk_34 = sub_7100505c00(tACDItem);
    sSalvageItemInternal(tACDItem, *ptACDPlayer, tResultsMessage, bReturnedGems);
    PlayerList listDestPlayers(PlayerListGetElementPool());
    PlayerListGetSingle(listDestPlayers, ptACDPlayer->id);
    MessageSendToClient(listDestPlayers, SMSG_SALVAGE_RESULT, &tResultsMessage, sizeof(tResultsMessage));
    if (bReturnedGems)
    {
        SimpleMessage tMessage;
        MessageSendToClient(listDestPlayers, SMSG_RETURNED_GEMS_NOTIFICATION, &tMessage, sizeof(tMessage));
    }
    return TRUE;
}
