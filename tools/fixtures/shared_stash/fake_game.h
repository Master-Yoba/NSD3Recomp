// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Minimal synthetic game API for compiling the real shared stash hooks. These
// classes don't serialize protobuf; the profile save stub snapshots the account
// put on the normal save path. Repeated item entries have stable addresses.
#include <array>
#include <cstdint>
#include <deque>

using int32 = std::int32_t;
using uint64 = std::uint64_t;
using BOOL = bool;
constexpr BOOL FALSE = false;
constexpr BOOL TRUE = true;
constexpr int SAVED_SLOT_PLAYER_SHARED_STASH = 1;
constexpr int SAVED_SLOT_ITEM_SOCKETS = 2;
constexpr int ATTRIBUTE_SHARED_STASH_SLOTS = 0;
constexpr int ACCOUNT_PARTITION_SEASON_NORMAL = 2;
constexpr int ACCOUNT_PARTITION_SEASON_HARDCORE = 3;

struct FastAttribKey { explicit FastAttribKey(int) {} };
inline bool ItemIsLargeSlotItem(int gbid) { return gbid == 2; }
inline int GetPartition(BOOL hardcore, BOOL seasonal) { return 2 * seasonal + hardcore; }

namespace D3 {
namespace AttributeSerializer {
struct SavedAttributes { int slots = 0; };
}
namespace OnlineService {
struct ItemId {
    uint64 high = 0, low = 0;
    uint64 id_high() const { return high; }
    uint64 id_low() const { return low; }
    void set_id_low(uint64 value) { low = value; }
};
}
namespace Items {
struct Generator {
    int base = 1;
    const Generator & gb_handle() const { return *this; }
    int gbid() const { return base; }
};
struct SavedItem {
    int slot = SAVED_SLOT_PLAYER_SHARED_STASH;
    int hireling = 0;
    int square = 0;
    Generator gen;
    OnlineService::ItemId itemId, parentId;
    bool socketed = false;
    int marker = 0; // A distinct payload, independent of regenerated item IDs.
    int item_slot() const { return slot; }
    int hireling_class() const { return hireling; }
    int square_index() const { return square; }
    void set_square_index(int value) { square = value; }
    const Generator & generator() const { return gen; }
    const OnlineService::ItemId & id() const { return itemId; }
    OnlineService::ItemId * mutable_id() { return &itemId; }
    const OnlineService::ItemId & socket_id() const { return parentId; }
    OnlineService::ItemId * mutable_socket_id() { socketed = true; return &parentId; }
    bool has_socket_id() const { return socketed; }
    void CopyFrom(const SavedItem & source) { *this = source; }
};
struct ItemList {
    std::deque<SavedItem> storage;
    const std::deque<SavedItem> & items() const { return storage; }
    const SavedItem & items(int i) const { return storage.at(i); }
    int items_size() const { return static_cast<int>(storage.size()); }
    SavedItem * add_items() { storage.emplace_back(); return &storage.back(); }
    void Swap(ItemList * other) { storage.swap(other->storage); }
    void CopyFrom(const ItemList & source) { *this = source; }
};
}
namespace Account {
struct AccountPartition {
    int number;
    AttributeSerializer::SavedAttributes attrs;
    Items::ItemList inventory;
    int partition_id() const { return number; }
    const AttributeSerializer::SavedAttributes & saved_attributes() const { return attrs; }
    AttributeSerializer::SavedAttributes * mutable_saved_attributes() { return &attrs; }
    const Items::ItemList & items() const { return inventory; }
    Items::ItemList * mutable_items() { return &inventory; }
};
struct SavedDefinition {
    std::array<AccountPartition, 6> parts{{{0, {}, {}}, {1, {}, {}}, {2, {}, {}},
                                         {3, {}, {}}, {4, {}, {}}, {5, {}, {}}}};
    std::array<AccountPartition, 6> * mutable_partitions() { return &parts; }
};
}
}

inline int32 AccountDefinitionSavedAttributeGetInt(
    const D3::AttributeSerializer::SavedAttributes & attrs, const FastAttribKey &, int32)
{
    return attrs.slots;
}
inline void AccountDefinitionSavedAttributeWriteInt(
    D3::AttributeSerializer::SavedAttributes & attrs, const FastAttribKey &, int32 value)
{
    attrs.slots = value;
}

namespace Console {
namespace GamerProfile {
struct SaveCallback {};
extern BOOL IsActive(int32);
extern BOOL IsAccountLoaded(int32);
extern D3::Account::SavedDefinition & GetAccount(int32);
extern void Save(int32, SaveCallback);
}
namespace Online {
extern BOOL PartyIsInParty(int32);
extern void PartyUpdatePlayerHero(int32);
}
}

int d3_mod_start_on(const char *);
