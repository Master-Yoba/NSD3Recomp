// SPDX-License-Identifier: GPL-3.0-or-later
#include "fake_game.h"

#include <cstdlib>
#include <cstring>
#include <iostream>
#include <set>

void D3ModSharedStashMerge();
void D3ModSharedStashForParty(D3::Account::SavedDefinition &, BOOL, BOOL, BOOL);
D3::Account::AccountPartition & D3ModSharedStashSavePartition(
    D3::Account::SavedDefinition &, D3::Account::AccountPartition &);

namespace {
using D3::Account::SavedDefinition;
using D3::Account::AccountPartition;
using D3::Items::SavedItem;
SavedDefinition live, saved, party;
int saves = 0, refreshes = 0;
bool enabled = true, loaded = true;

#define CHECK(c) do { if (!(c)) { std::cerr << "line " << __LINE__ << ": " << #c << '\n'; std::exit(1); } } while (false)

SavedItem & add(AccountPartition & p, int marker, int square, bool tall = false)
{
    SavedItem & i = *p.mutable_items()->add_items();
    i.marker = marker;
    i.set_square_index(square);
    i.gen.base = tall ? 2 : 1;
    i.itemId = {7, static_cast<uint64>(marker)};
    return i;
}

void gem(AccountPartition & p, int marker, const SavedItem & owner)
{
    SavedItem & g = add(p, marker, 0);
    g.slot = SAVED_SLOT_ITEM_SOCKETS;
    *g.mutable_socket_id() = owner.id();
}

void full()
{
    auto & normal = live.parts[0];
    auto & seasonal = live.parts[2];
    normal.attrs.slots = seasonal.attrs.slots = 70;
    for (int n = 0; n < 70; ++n)
        add(normal, 100 + n, n);
    gem(seasonal, 2, add(seasonal, 1, 0));
    D3ModSharedStashMerge();
    CHECK(saves == 0);
    CHECK(normal.items().items_size() == 70);
    CHECK(seasonal.items().items_size() == 2);
    CHECK(seasonal.items().items(0).marker == 1 && seasonal.items().items(1).marker == 2);
    CHECK(seasonal.items().items(1).socket_id().id_low() == seasonal.items().items(0).id().id_low());
    // Open one square, then confirm the next menu update moves just that pair.
    normal.mutable_items()->storage.pop_back();
    D3ModSharedStashMerge();
    CHECK(saves == 1);
    CHECK(live.parts[2].items().items_size() == 0);
    CHECK(saved.parts[0].items().items(69).marker == 1);
    CHECK(saved.parts[0].items().items(70).marker == 2);
    CHECK(saved.parts[0].items().items(70).socket_id().id_low() == saved.parts[0].items().items(69).id().id_low());
}

void roundTrip()
{
    live.parts[0].attrs.slots = 70;
    live.parts[2].attrs.slots = 140;
    // The only free square on page one is at its last row; a tall item
    // must start on page two, not straddle pages.
    for (int n = 0; n < 70; ++n)
        if (n != 63)
            add(live.parts[0], 100 + n, n);
    gem(live.parts[2], 2, add(live.parts[2], 1, 0, true));
    add(live.parts[2], 3, 2);
    add(live.parts[2], 4, 4).hireling = 1;
    add(live.parts[4], 5, 1); // Solo seasonal partition is not shared.
    D3ModSharedStashMerge();
    CHECK(saves == 1 && refreshes == 1);
    // Simulate reloading the snapshot handed to the profile save hook.
    live = saved;
    D3ModSharedStashMerge();
    CHECK(saves == 1);
    CHECK(live.parts[0].attrs.slots == 140 && live.parts[2].attrs.slots == 140);
    std::set<uint64> ids;
    const SavedItem * item = nullptr;
    for (const SavedItem & i : live.parts[0].items().items())
    {
        CHECK(ids.insert(i.id().id_low()).second);
        if (i.marker == 1)
        {
            CHECK(i.square_index() == 70);
            item = &i;
        }
        if (i.marker == 2)
        {
            CHECK(item && i.socket_id().id_high() == item->id().id_high());
            CHECK(i.socket_id().id_low() == item->id().id_low());
        }
        if (i.marker == 3)
            CHECK(i.square_index() == 63);
    }
    CHECK(ids.size() == 72);
    CHECK(live.parts[2].items().items_size() == 1 && live.parts[2].items().items(0).marker == 4);
    CHECK(live.parts[4].items().items_size() == 1 && live.parts[4].items().items(0).marker == 5);
    CHECK(party.parts[0].items().items_size() == 72);
    auto join = live;
    D3ModSharedStashForParty(join, false, true, false);
    CHECK(join.parts[2].items().items_size() == 72);
    CHECK(&D3ModSharedStashSavePartition(join, join.parts[2]) == &join.parts[0]);
    CHECK(&D3ModSharedStashSavePartition(join, join.parts[4]) == &join.parts[4]);
    auto solo = live;
    D3ModSharedStashForParty(solo, false, true, true);
    CHECK(solo.parts[4].items().items_size() == 1 && solo.parts[2].items().items_size() == 1);
}

void guards()
{
    live.parts[1].attrs.slots = live.parts[3].attrs.slots = 70;
    add(live.parts[3], 10, 1);
    enabled = false;
    D3ModSharedStashMerge();
    CHECK(saves == 0);
    CHECK(&D3ModSharedStashSavePartition(live, live.parts[3]) == &live.parts[3]);
    enabled = true;
    loaded = false;
    D3ModSharedStashMerge();
    CHECK(saves == 0);
    loaded = true;
    D3ModSharedStashMerge();
    CHECK(saves == 1);
    CHECK(live.parts[0].items().items_size() == 0);
    CHECK(live.parts[1].items().items_size() == 1 && live.parts[3].items().items_size() == 0);
    CHECK(&D3ModSharedStashSavePartition(live, live.parts[3]) == &live.parts[1]);
}
}

extern "C" void d3_overlay_toast(const char *, float) {}
int d3_mod_start_on(const char * name) { CHECK(std::strcmp(name, "stash_shared") == 0); return enabled; }
BOOL Console::GamerProfile::IsActive(int32 user) { return user == 0; }
BOOL Console::GamerProfile::IsAccountLoaded(int32 user) { return user == 0 && loaded; }
SavedDefinition & Console::GamerProfile::GetAccount(int32 user) { CHECK(user == 0); return live; }
void Console::GamerProfile::Save(int32 user, SaveCallback) { CHECK(user == 0); ++saves; saved = live; }
BOOL Console::Online::PartyIsInParty(int32 user) { return user == 0; }
void Console::Online::PartyUpdatePlayerHero(int32 user) { CHECK(user == 0); ++refreshes; party = live; }

int main(int argc, char ** argv)
{
    CHECK(argc == 2);
    if (std::strcmp(argv[1], "full") == 0)
        full();
    else if (std::strcmp(argv[1], "round-trip") == 0)
        roundTrip();
    else if (std::strcmp(argv[1], "guards") == 0)
        guards();
    else
        CHECK(false);
}
