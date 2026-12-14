// The loot filter (issue 404): what both the game (src/mods/salvage.cpp) and the F10 overlay's
// Loot Filter page (src/host/overlay_loot.cpp) need to know. Plain C++ only: the overlay is
// built without the game's headers.
//
// The wishlist lives in <save folder>/wishlist.txt, written by the overlay and read by the game
// (again whenever it changes). Each block is one wished-for item, in salvage.txt's language:
//
//     Keep Oculus Ring
//     item = Unique_Ring_017_x1           # the item's names in the game's data (or as shown)
//     ancient = only                      # optional: only ancient or primal ones (or "only primal")
//     stat = crit_chance                  # optional: only ones that rolled all of these stats
//
// A wishlisted item is always kept (never salvaged) and picked up when walked over, and a
// message says so when one drops.
#pragma once

#include <string>
#include <vector>

namespace D3ModLoot {

// The stats a wish (or a "stat =" rule) can ask for. The game side maps each key to the
// attributes its affixes give (src/mods/salvage.cpp, kStatAttributes), in the same order.
struct Stat
{
    const char * key;
    const char * label;
};

static const Stat kStats[] = {
    {"str", "Strength"},
    {"dex", "Dexterity"},
    {"int", "Intelligence"},
    {"vit", "Vitality"},
    {"crit_chance", "Critical Hit Chance"},
    {"crit_damage", "Critical Hit Damage"},
    {"attack_speed", "Attack Speed"},
    {"cooldown", "Cooldown Reduction"},
    {"resource_cost", "Resource Cost Reduction"},
    {"area_damage", "Area Damage"},
    {"elite_damage", "Damage to Elites"},
    {"elite_reduction", "Damage Reduction from Elites"},
    {"elemental_damage", "Elemental Skill Damage (Fire, Cold...)"},
    {"skill_damage", "Damage of One Skill"},
    {"damage_percent", "Weapon Damage %"},
    {"weapon_damage", "Added Damage (min-max)"},
    {"life_percent", "Life %"},
    {"life_per_hit", "Life per Hit"},
    {"life_per_kill", "Life per Kill"},
    {"life_regen", "Life Regeneration"},
    {"all_resist", "All Resistance"},
    {"resist", "One Resistance"},
    {"armor", "Armor"},
    {"movement", "Movement Speed"},
    {"sockets", "Sockets"},
    {"pickup_radius", "Pickup Radius"},
    {"melee_reduction", "Melee Damage Reduction"},
    {"ranged_reduction", "Ranged Damage Reduction"},
    {"globe_health", "Health Globes Heal"},
    {"thorns", "Thorns"},
    {"block", "Block Chance"},
    {"gold_find", "Gold Find"},
    {"magic_find", "Magic Find"},
};
static const int kStatCount = (int)(sizeof(kStats) / sizeof(kStats[0]));

// One legendary or set item the wishlist can name: the name shown in the game, the names of
// its rows in the game's data (old copies and class versions share a shown name), its item
// type as shown, and "legendary" or "set".
struct CatalogItem
{
    std::string display;
    std::vector<std::string> names;
    std::string type;
    std::string rarity;
};

}  // namespace D3ModLoot

// The game's list of legendary and set items, for the overlay. false until it is ready: the
// game builds it on its own thread once asked, and only while a game is running.
bool D3ModLootCatalog(std::vector<D3ModLoot::CatalogItem> & items);
