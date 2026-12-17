// One stash for seasonal and non-seasonal heroes (setting stash_shared, issue #462).
//
// The account keeps a stash per side (its partitions: 0 normal, 1 hardcore, 2 seasonal,
// 3 seasonal hardcore; 4 and 5, Solo Self-Found seasonal, are left alone). With the setting on
// (read as the game started, so it can't change under a running game):
//  - On the main menu (D3ModSharedStashMerge, from the UIConsoleMainMenu.cpp patch), the
//    seasonal stash's items move into the free squares of the non-seasonal stash of the same
//    mode (normal or hardcore), with their gems, and both sides get the larger stash size.
//    Nothing is deleted: an item that doesn't fit stays in the seasonal stash, where it shows
//    again with the setting off (or when the season ends, in the Mailbox's Season Cache).
//  - A seasonal hero joining a game (D3ModSharedStashForParty, from ConsoleParty.cpp's
//    UpdateAccountAndHero) is handed the non-seasonal stash in place of its own.
//  - Its saves (D3ModSharedStashSavePartition, from CHero::Synchronize) write the stash back
//    to the non-seasonal side.
// The merge only runs outside a game, where no hero has the stash loaded.
#include "X/Common/ActorInventory.h"
#include "X/Common/Items.h"
#include "X/Common/Partition.h"
#include "X/Common/Attributes/FastAttribConstantsSwig.h"
#include "X/Common/Attributes/FastAttributeStructs.h"
#include "X/Common/Protobuf/Account.pb.h"
#include "X/Common/Protobuf/Items.pb.h"
#include "X/Common/Protobuf/AttributeSerializer.pb.h"
#include "X/Client/Console/GamerProfile.h"
#include "X/Client/Console/Online.h"

#include <stdio.h>
#include <string.h>
#include <vector>

int32 AccountDefinitionSavedAttributeGetInt(const D3::AttributeSerializer::SavedAttributes & tAttributes, const FastAttribKey & tKey, int32 nDefault);  // X/Common/Definitions/AccountDefinition.cpp
void AccountDefinitionSavedAttributeWriteInt(D3::AttributeSerializer::SavedAttributes &, const FastAttribKey &, int32);
namespace Console { namespace GamerProfile { BOOL IsAccountLoaded(int32 nUserIdx); } }  // GamerProfileNX64.cpp
extern "C" __attribute__((weak)) void d3_overlay_toast(const char * szText, float flSeconds);  // src/host/overlay.cpp

namespace {

const int kStashWidth = 7;
const int kPageHeight = 10;
const int kGridTabs = 100;  // the stash grid's height in pages (ActorInventory.cpp patch)

bool sOn()
{
    return d3_mod_start_on("stash_shared") != 0;
}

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

int sSlots(const D3::Account::AccountPartition & tPartition)
{
    return AccountDefinitionSavedAttributeGetInt(tPartition.saved_attributes(), FastAttribKey(ATTRIBUTE_SHARED_STASH_SLOTS), 0);
}

// Raises both sides' stash size to the larger of the two, so either side's items fit.
int sEvenSlots(D3::Account::AccountPartition & tA, D3::Account::AccountPartition & tB)
{
    int nSlots = sSlots(tA) > sSlots(tB) ? sSlots(tA) : sSlots(tB);
    if (nSlots > kStashWidth * kPageHeight * kGridTabs)
    {
        nSlots = kStashWidth * kPageHeight * kGridTabs;
    }
    if (nSlots <= 0)
    {
        return 0;
    }
    if (sSlots(tA) < nSlots)
    {
        AccountDefinitionSavedAttributeWriteInt(*tA.mutable_saved_attributes(), FastAttribKey(ATTRIBUTE_SHARED_STASH_SLOTS), nSlots);
    }
    if (sSlots(tB) < nSlots)
    {
        AccountDefinitionSavedAttributeWriteInt(*tB.mutable_saved_attributes(), FastAttribKey(ATTRIBUTE_SHARED_STASH_SLOTS), nSlots);
    }
    return nSlots;
}

bool sIsStashItem(const D3::Items::SavedItem & tItem)
{
    return tItem.item_slot() == SAVED_SLOT_PLAYER_SHARED_STASH && tItem.hireling_class() == 0;
}

bool sSameId(const D3::OnlineService::ItemId & a, const D3::OnlineService::ItemId & b)
{
    return a.id_high() == b.id_high() && a.id_low() == b.id_low();
}

// Moves the seasonal side's stash items into the free squares of the normal side's.
// Returns the number moved; *pnLeft gets the number that didn't fit.
int sMerge(D3::Account::AccountPartition & tTo, D3::Account::AccountPartition & tFrom, int * pnLeft)
{
    *pnLeft = 0;
    int nFromItems = 0;
    for (const D3::Items::SavedItem & tItem : tFrom.items().items())
    {
        nFromItems += sIsStashItem(tItem) ? 1 : 0;
    }
    if (nFromItems == 0)
    {
        return 0;
    }
    const int nSlots = sEvenSlots(tTo, tFrom);
    const int nRows = nSlots / kStashWidth;
    std::vector<char> arUsed((size_t)nRows * kStashWidth, 0);
    uint64 uTopId = 0;
    for (const D3::Items::SavedItem & tItem : tTo.items().items())
    {
        if (tItem.id().id_low() > uTopId)
        {
            uTopId = tItem.id().id_low();
        }
        if (!sIsStashItem(tItem))
        {
            continue;
        }
        const int nAt = tItem.square_index();
        const int nTall = ItemIsLargeSlotItem(tItem.generator().gb_handle().gbid()) ? 2 : 1;
        for (int y = 0; y < nTall; y++)
        {
            const int n = nAt + y * kStashWidth;
            if (n >= 0 && n < (int)arUsed.size())
            {
                arUsed[n] = 1;
            }
        }
    }

    D3::Items::ItemList tKeep;
    std::vector<int> arMoved;  // indexes into tFrom of the stash items moved
    int nMoved = 0;
    bool abFull[3] = {};  // by height: no room for such an item, so don't look again (this runs every frame)
    for (int i = 0; i < tFrom.items().items_size(); i++)
    {
        const D3::Items::SavedItem & tItem = tFrom.items().items(i);
        if (!sIsStashItem(tItem))
        {
            continue;
        }
        const int nTall = ItemIsLargeSlotItem(tItem.generator().gb_handle().gbid()) ? 2 : 1;
        int nFound = -1;
        for (int nAt = 0; !abFull[nTall] && nAt < (int)arUsed.size() && nFound < 0; nAt++)
        {
            const int y = nAt / kStashWidth;
            if (arUsed[nAt] || (nTall == 2 && ((y + 1) % kPageHeight == 0 || y + 1 >= nRows || arUsed[nAt + kStashWidth])))
            {
                continue;
            }
            nFound = nAt;
        }
        if (nFound < 0)
        {
            abFull[nTall] = true;
            ++*pnLeft;
            continue;
        }
        for (int y = 0; y < nTall; y++)
        {
            arUsed[nFound + y * kStashWidth] = 1;
        }
        const D3::OnlineService::ItemId tOldId = tItem.id();
        D3::Items::SavedItem & tNew = *tTo.mutable_items()->add_items();
        tNew.CopyFrom(tItem);
        tNew.set_square_index(nFound);
        tNew.mutable_id()->set_id_low(++uTopId);
        // Its gems (socket records point at the item's id) go with it.
        for (const D3::Items::SavedItem & tGem : tFrom.items().items())
        {
            if (tGem.item_slot() == SAVED_SLOT_ITEM_SOCKETS && tGem.has_socket_id() && sSameId(tGem.socket_id(), tOldId))
            {
                D3::Items::SavedItem & tNewGem = *tTo.mutable_items()->add_items();
                tNewGem.CopyFrom(tGem);
                *tNewGem.mutable_socket_id() = tNew.id();
                tNewGem.mutable_id()->set_id_low(++uTopId);
            }
        }
        arMoved.push_back(i);
        nMoved++;
    }
    if (nMoved == 0)
    {
        return 0;
    }
    // What stays on the seasonal side: everything not moved, and gems whose item stayed.
    for (int i = 0; i < tFrom.items().items_size(); i++)
    {
        const D3::Items::SavedItem & tItem = tFrom.items().items(i);
        bool bMoved = false;
        for (int j : arMoved)
        {
            const D3::Items::SavedItem & tMoved = tFrom.items().items(j);
            if (j == i || (tItem.item_slot() == SAVED_SLOT_ITEM_SOCKETS && tItem.has_socket_id() && sSameId(tItem.socket_id(), tMoved.id())))
            {
                bMoved = true;
                break;
            }
        }
        if (!bMoved)
        {
            tKeep.add_items()->CopyFrom(tItem);
        }
    }
    tFrom.mutable_items()->Swap(&tKeep);
    return nMoved;
}

}  // namespace

// From the main menu's update: merges each signed-in player's seasonal stashes into the
// non-seasonal ones, and saves when anything moved.
void D3ModSharedStashMerge()
{
    if (!sOn())
    {
        return;
    }
    for (int32 nUser = 0; nUser < 4; nUser++)
    {
        if (!::Console::GamerProfile::IsActive(nUser) || !::Console::GamerProfile::IsAccountLoaded(nUser))
        {
            continue;
        }
        D3::Account::SavedDefinition & tAccount = ::Console::GamerProfile::GetAccount(nUser);
        int nMovedAll = 0, nLeftAll = 0;
        for (int bHardcore = 0; bHardcore < 2; bHardcore++)
        {
            D3::Account::AccountPartition * ptTo = sPartition(tAccount, GetPartition(bHardcore, FALSE));
            D3::Account::AccountPartition * ptFrom = sPartition(tAccount, GetPartition(bHardcore, TRUE));
            if (!ptTo || !ptFrom)
            {
                continue;
            }
            int nLeft = 0;
            nMovedAll += sMerge(*ptTo, *ptFrom, &nLeft);
            nLeftAll += nLeft;
        }
        static int s_anLeftSaid[4];
        if (nMovedAll == 0 && nLeftAll == s_anLeftSaid[nUser])
        {
            continue;
        }
        s_anLeftSaid[nUser] = nLeftAll;
        if (nMovedAll > 0)
        {
            ::Console::GamerProfile::Save(nUser, ::Console::GamerProfile::SaveCallback());
            // The party keeps the copy of the account that the hero joins a game with, made when
            // the hero was chosen. Left as it was, the hero would join with the stash from before
            // the move, and that game's save would then write it back over the moved items.
            if (::Console::Online::PartyIsInParty(nUser))
            {
                ::Console::Online::PartyUpdatePlayerHero(nUser);
            }
        }
        char szText[160];
        if (nLeftAll > 0)
        {
            snprintf(szText, sizeof szText, "Shared stash: %d seasonal item(s) moved in, %d didn't fit and stay in the seasonal stash", nMovedAll, nLeftAll);
        }
        else
        {
            snprintf(szText, sizeof szText, "Shared stash: %d seasonal item(s) moved into the stash", nMovedAll);
        }
        fprintf(stderr, "shared stash: player %d: %s\n", nUser + 1, szText);
        if (d3_overlay_toast && (nMovedAll > 0 || nLeftAll > 0))
        {
            d3_overlay_toast(szText, 6.0f);
        }
    }
}

// The account copy a hero joins a game with (ConsoleParty.cpp), before it is cut down to the
// hero's own partition: a seasonal hero gets the non-seasonal stash, and both sides' larger size.
void D3ModSharedStashForParty(D3::Account::SavedDefinition & tAccount, BOOL bHardcore, BOOL bSeasonal, BOOL bSolo)
{
    if (!sOn() || bSolo)
    {
        return;
    }
    D3::Account::AccountPartition * ptNormal = sPartition(tAccount, GetPartition(bHardcore, FALSE));
    D3::Account::AccountPartition * ptSeason = sPartition(tAccount, GetPartition(bHardcore, TRUE));
    if (!ptNormal || !ptSeason)
    {
        return;
    }
    sEvenSlots(*ptNormal, *ptSeason);
    if (!bSeasonal)
    {
        return;
    }
    ptSeason->mutable_items()->CopyFrom(ptNormal->items());
    fprintf(stderr, "shared stash: seasonal hero joins with the shared stash (%d items)\n", ptSeason->items().items_size());
}

// Where CHero::Synchronize writes the stash: the hero's own partition, or with the setting on
// a seasonal hero's non-seasonal one.
D3::Account::AccountPartition & D3ModSharedStashSavePartition(D3::Account::SavedDefinition & tAccount, D3::Account::AccountPartition & tPartition)
{
    const int nId = (int)tPartition.partition_id();
    if (!sOn() || (nId != ACCOUNT_PARTITION_SEASON_NORMAL && nId != ACCOUNT_PARTITION_SEASON_HARDCORE))
    {
        return tPartition;
    }
    D3::Account::AccountPartition * ptNormal = sPartition(tAccount, GetPartition(nId == ACCOUNT_PARTITION_SEASON_HARDCORE, FALSE));
    if (!ptNormal)
    {
        return tPartition;
    }
    sEvenSlots(*ptNormal, tPartition);
    return *ptNormal;
}
