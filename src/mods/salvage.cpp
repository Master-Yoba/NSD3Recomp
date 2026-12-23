// Auto salvage (issue 378): items a hero picks up are salvaged at once, as at the blacksmith,
// when they match what the player chose. Two ways to choose:
//
//   auto_salvage      (Mods > Gameplay > "Auto salvage") 1 salvages grey and white items, 2 also
//                     blue (magic) ones, 3 also yellow (rare) ones. Legendary, set, ancient and
//                     primal items are never salvaged by this row.
//   salvage_filters   (Mods > Gameplay > "Salvage filters") reads Keep and Salvage blocks from
//                     <save folder>/salvage.txt, asked before the row. The file is read again when
//                     it changes, so blocks can be edited and switched while the game runs.
//
// salvage.txt works like a Path of Exile loot filter: blocks of rules, read from the top, and the
// first turned-on block an item meets decides. A Keep block keeps what it matches, so a Keep above
// a broad Salvage block protects items from it (and from the Auto salvage row). An item no block
// matches falls to the Auto salvage row. A block starts with Salvage or Keep (and an optional
// name), or with a name in brackets (a Salvage block); the lines under it are its rules, all of
// which an item must meet:
//
//     # Comments start with #.
//     Keep Anything with crit damage
//     affix = Crit_Damage_Percent         # has any of these affixes (the game's affix names)
//
//     Keep Good rings
//     type = Ring
//     ancient = only                      # only ancient or primal items
//
//     Salvage Low blues and yellows
//     quality = magic, rare               # inferior, normal, magic, rare, legendary, set
//     level < 70                          # the item's required level; <, <=, >, >=, = or !=
//
//     Salvage Legendaries for other classes
//     quality = legendary, set
//     class = other                       # items this hero's class can't use (mine: ones it can)
//     hero = wizard, ai 1                 # who picks it up: a class, me, ai, ai 1-3
//     type != Ring, Amulet                # the game's item type names: Weapon, Armor, Jewelry,
//                                         # Sword, Helm, Boots... (a type's children count)
//     sockets = 0                         # sockets, compared like level
//
//     [Old style name]                    # a Salvage block
//     off                                 # a block that is off is skipped
//
// Other rules: "not type = ...", "not affix = ..." (as !=), "ancient = no / yes / primal / only /
// only primal" (whether ancient and primal items may match). In a Salvage block, with no quality
// line legendary and set items don't match, and with no ancient line ancient and primal items
// don't match, so they are never salvaged by accident. A Keep block matches every quality and
// ancient rank unless it says otherwise. Items the game won't salvage (vendor-bought, potions,
// quest items), gems, crafting materials and items with a transmog are never salvaged.
// D3_SALVAGE_LOG=1 logs each item picked up, with its types, quality and affix names, and which
// block or row decided, to help write filters.
//
// How it fits in: ActorCommonData::AutoPickup (X/Common/ActorCommonData.cpp) and sGizmoPickupItem
// (X/Server/SGizmo.cpp), both patched, queue each item a hero picks up. When the bag has no room, an item
// that would be salvaged is salvaged where it lies instead (D3ModAutoSalvageGround, issue 392). The queue is worked through
// at the next server update (D3ModCheatsUpdate, src/mods/cheats.cpp), where the item is in the bag,
// through the game's own salvage (SSalvage::TrySalvage, X/Server/Crafting/SSalvage.cpp): the
// materials, gems in sockets and Forgotten Souls come back as at the blacksmith. In a shared game the
// host's settings and file count, for everyone's pickups.
//
// The loot filter (issue 404, Mods > Loot Filter, src/mods/loot.h) adds:
//   loot_grey ... loot_primal  one row per rarity (grey, white, blue, yellow, legendary, set, and
//                     ancient and primal legendary and set items): 0 leaves such items to the game,
//                     1 picks them up when walked over, 2 picks them up and salvages them. Asked
//                     after salvage.txt and before the Auto salvage row.
//   loot_wishlist     (on unless 0) the Keep blocks in <save folder>/wishlist.txt, which the F10
//                     overlay's Loot Filter page writes, are asked first of all: a wished-for item
//                     is never salvaged, is picked up when walked over, and a message says so when
//                     one drops (loot_wishlist_message, on unless 0).
// and two rules for both files: "item = <names>" (the item's names in the game's data, such as
// Unique_Ring_017_x1, or its name as shown, such as Oculus Ring) and "stat = <stats>" (every one
// of loot.h's stat keys, such as crit_chance, must be on the item; "not stat" for none of them).
// Pickups are asked by the patched ActorCommonData::AutoPickup (D3ModLootAutoPickup) and drops
// by the patched Flippies.cpp (D3ModLootDropped). The overlay's item list comes from here
// (D3ModLootCatalog), built on the server's thread once asked.
#include "loot.h"
#include "X/Common/ActorCommonData.h"
#include "X/Common/ActorInventory.h"
#include "X/Common/Actors/ActorEffectCommon.h"
#include "X/Common/Crafting/Salvage.h"
#include "X/Common/Definitions/GameBalanceDefinition.h"
#include "X/Common/GameBalance.h"
#include "X/Common/Game.h"
#include "X/Common/Items.h"
#include "X/Common/Player.h"
#include "X/Common/ThreadGlobals.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#include <algorithm>
#include <atomic>
#include <map>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

extern "C" const char * d3_save_dir(void);  // src/nn/fs/fs.cpp
namespace SSalvage { BOOL TrySalvage(Player & tPlayer, ActorCommonData & tACDItem); }  // X/Server/Crafting/SSalvage.cpp
BOOL ItemMeetsOwnerClassRestrictions(const GBID gbidItem, const PlayerClass ePlayerClass, BOOL bCheckLegendaryClassDropWeight);  // X/Common/Items.cpp
PickupResponse ACDInventoryCanPickup(const ActorCommonData & tACDPickee, const ActorCommonData & tACDItem, BOOL bTryStashFirst, PickupResult * ptResult, BOOL bTryStashOnly, BOOL bAllowAutoEquip);  // X/Common/ActorInventory.cpp
PickupResponse SACDInventoryPickup(const ACDID idACDPickee, const ACDID idACDItem, const EffectType ePickupEffect, const BOOL fAddToDirtyItemList, const BOOL bTryStashFirst, ACDID * idACDStackDest, BOOL bPlayEffects, BOOL bTryStashOnly, BOOL bPickedUpViaCompanion, BOOL bAllowAutoEquip);
BOOL PlayersAreLocalToEachOther(const Player & tPlayer0, const Player & tPlayer1);  // X/Common/Player.cpp
BOOL ACDIsParticipatingInTieredLootRun(const ActorCommonData & tACD);
DataIDMemoryPool * MemoryPoolsGetDATAIDListPool();  // X/Sigma/MemoryPools.cpp
void ACDsIntersectSphere(const WorldPlace & tPlace, const WorldDistance wdRadius, const ACDID idACDIgnore, XPooledDataIDList & listACDs, uint32 dwSphereTreeFlags);  // X/Common/Actors/ActorCollision.cpp
int D3ModAiHeroOf(const Player * ptPlayer);  // src/mods/ai_heroes.cpp
int D3ModAiHeroOfId(uint64_t uHeroId);
bool D3ModAiHeroGathers(int nHero);
extern "C" __attribute__((weak)) void d3_overlay_toast(const char * szText, float flSeconds);  // src/host/overlay.cpp

namespace {

enum Quality
{
    Q_INFERIOR = 1 << 0,
    Q_NORMAL = 1 << 1,
    Q_MAGIC = 1 << 2,
    Q_RARE = 1 << 3,
    Q_LEGENDARY = 1 << 4,
    Q_SET = 1 << 5,
};

struct Filter
{
    std::string name;
    bool on = true;
    bool keep = false;       // a Keep block: what it matches is kept and nothing below is asked
    unsigned qualities = 0;  // 0: unset (Salvage: any but legendary and set; Keep: any)
    std::vector<GBID> types, notTypes, affixes, notAffixes;
    int cls = 0;             // 1 mine, 2 other
    int levelMin = 0, levelMax = 1 << 30;
    int socketsMin = 0, socketsMax = 1 << 30;
    int ancient = -1;        // -1 unset, 0 no, 1 yes (not primal), 2 primal (any), 3 only, 4 only primal
    std::vector<GBID> items, notItems;              // "item =": the data's names
    std::vector<std::string> itemNames, notItemNames;  // and the names as shown, lower case
    std::vector<int> stats, notStats;               // "stat =": indexes into D3ModLoot::kStats
    unsigned heroes = 0;     // "hero =": who picks it up, HeroBits; 0 anybody
    bool bNotHero = false;   // "not hero"
};

// "hero =" in a block: the person's own hero, any AI hero, one of them, or a hero of a class.
enum HeroBits
{
    H_CLASS = 1 << 0,  // and the next six, by PlayerClass
    H_ME = 1 << 8,
    H_AI = 1 << 9,     // and the next three for AI hero 1-3
};

// The attributes each of loot.h's stats comes from, in kStats' order: an item has the stat when
// one of its affixes gives one of these (whatever the attribute's parameter, such as the
// element or skill). Affixes, not attribute values, so unidentified items count too.
const Attrib kStatAttributes[][8] = {
    {ATTRIBUTE_STRENGTH_ITEM, -1, -1, -1, -1, -1, -1, -1},
    {ATTRIBUTE_DEXTERITY_ITEM, -1, -1, -1, -1, -1, -1, -1},
    {ATTRIBUTE_INTELLIGENCE_ITEM, -1, -1, -1, -1, -1, -1, -1},
    {ATTRIBUTE_VITALITY_ITEM, -1, -1, -1, -1, -1, -1, -1},
    {ATTRIBUTE_CRIT_PERCENT_BONUS_CAPPED, -1, -1, -1, -1, -1, -1, -1},
    {ATTRIBUTE_CRIT_DAMAGE_PERCENT, -1, -1, -1, -1, -1, -1, -1},
    {ATTRIBUTE_ATTACKS_PER_SECOND_PERCENT, ATTRIBUTE_ATTACKS_PER_SECOND_ITEM_PERCENT, ATTRIBUTE_ATTACKS_PER_SECOND_ITEM_BONUS, -1, -1, -1, -1, -1},
    {ATTRIBUTE_POWER_COOLDOWN_REDUCTION_PERCENT_ALL, -1, -1, -1, -1, -1, -1, -1},
    {ATTRIBUTE_RESOURCE_COST_REDUCTION_PERCENT_ALL, -1, -1, -1, -1, -1, -1, -1},
    {ATTRIBUTE_SPLASH_DAMAGE_EFFECT_PERCENT, -1, -1, -1, -1, -1, -1, -1},
    {ATTRIBUTE_DAMAGE_PERCENT_BONUS_VS_ELITES, -1, -1, -1, -1, -1, -1, -1},
    {ATTRIBUTE_DAMAGE_PERCENT_REDUCTION_FROM_ELITES, -1, -1, -1, -1, -1, -1, -1},
    {ATTRIBUTE_DAMAGE_DEALT_PERCENT_BONUS, ATTRIBUTE_DAMAGE_TYPE_PERCENT_BONUS, -1, -1, -1, -1, -1, -1},
    {ATTRIBUTE_POWER_DAMAGE_PERCENT_BONUS, -1, -1, -1, -1, -1, -1, -1},
    {ATTRIBUTE_DAMAGE_WEAPON_PERCENT_ALL, ATTRIBUTE_DAMAGE_WEAPON_PERCENT_BONUS, -1, -1, -1, -1, -1, -1},
    {ATTRIBUTE_DAMAGE_WEAPON_BONUS_MIN, ATTRIBUTE_DAMAGE_WEAPON_BONUS_DELTA, ATTRIBUTE_DAMAGE_MIN, ATTRIBUTE_DAMAGE_DELTA, ATTRIBUTE_DAMAGE_WEAPON_BONUS_MIN_X1, ATTRIBUTE_DAMAGE_WEAPON_BONUS_DELTA_X1, ATTRIBUTE_DAMAGE_WEAPON_MIN, ATTRIBUTE_DAMAGE_WEAPON_DELTA},
    {ATTRIBUTE_HITPOINTS_MAX_PERCENT_BONUS_ITEM, -1, -1, -1, -1, -1, -1, -1},
    {ATTRIBUTE_HITPOINTS_ON_HIT, -1, -1, -1, -1, -1, -1, -1},
    {ATTRIBUTE_HITPOINTS_ON_KILL, -1, -1, -1, -1, -1, -1, -1},
    {ATTRIBUTE_HITPOINTS_REGEN_PER_SECOND, -1, -1, -1, -1, -1, -1, -1},
    {ATTRIBUTE_RESIST_ALL, -1, -1, -1, -1, -1, -1, -1},
    {ATTRIBUTE_RESISTANCE, -1, -1, -1, -1, -1, -1, -1},
    {ATTRIBUTE_ARMOR_BONUS_ITEM, ATTRIBUTE_ARMOR_ITEM_PERCENT, -1, -1, -1, -1, -1, -1},
    {ATTRIBUTE_MOVEMENT_SCALAR, ATTRIBUTE_MOVEMENT_BONUS_RUN_SPEED, -1, -1, -1, -1, -1, -1},
    {ATTRIBUTE_SOCKETS, -1, -1, -1, -1, -1, -1, -1},
    {ATTRIBUTE_GOLD_PICKUP_RADIUS, -1, -1, -1, -1, -1, -1, -1},
    {ATTRIBUTE_DAMAGE_PERCENT_REDUCTION_FROM_MELEE, -1, -1, -1, -1, -1, -1, -1},
    {ATTRIBUTE_DAMAGE_PERCENT_REDUCTION_FROM_RANGED, -1, -1, -1, -1, -1, -1, -1},
    {ATTRIBUTE_HEALTH_GLOBE_BONUS_HEALTH, -1, -1, -1, -1, -1, -1, -1},
    {ATTRIBUTE_THORNS_FIXED, -1, -1, -1, -1, -1, -1, -1},
    {ATTRIBUTE_BLOCK_CHANCE_ITEM, ATTRIBUTE_BLOCK_CHANCE_BONUS_ITEM, -1, -1, -1, -1, -1, -1},
    {ATTRIBUTE_GOLD_FIND, -1, -1, -1, -1, -1, -1, -1},
    {ATTRIBUTE_MAGIC_FIND, -1, -1, -1, -1, -1, -1, -1},
};
static_assert(sizeof(kStatAttributes) / sizeof(kStatAttributes[0]) == (size_t)D3ModLoot::kStatCount, "a row for each of loot.h's stats");

std::mutex gLock;
std::vector<std::pair<ACDID, ACDID>> gQueue;  // (owner, item)
std::vector<Filter> gFilters;
std::vector<Filter> gWishlist;  // wishlist.txt's blocks, all Keep

bool sLog()
{
    static int s_n = -1;
    if (s_n < 0)
    {
        const char * sz = getenv("D3_SALVAGE_LOG");
        s_n = sz && *sz && *sz != '0';
    }
    return s_n != 0;
}

std::string sTrim(const std::string & s)
{
    size_t a = 0, b = s.size();
    while (a < b && isspace((unsigned char)s[a])) a++;
    while (b > a && isspace((unsigned char)s[b - 1])) b--;
    return s.substr(a, b - a);
}

std::string sLower(const std::string & s)
{
    std::string out(s);
    for (char & c : out) c = (char)tolower((unsigned char)c);
    return out;
}

std::vector<std::string> sList(const std::string & s)
{
    std::vector<std::string> out;
    size_t start = 0;
    while (start <= s.size())
    {
        size_t comma = s.find(',', start);
        if (comma == std::string::npos) comma = s.size();
        std::string part = sTrim(s.substr(start, comma - start));
        if (!part.empty()) out.push_back(part);
        start = comma + 1;
    }
    return out;
}

bool sYes(const std::string & s)
{
    return strcasecmp(s.c_str(), "yes") == 0 || strcasecmp(s.c_str(), "on") == 0 || s == "1" || strcasecmp(s.c_str(), "true") == 0;
}

// "<lo>..<hi>" bounds from an operator and a number.
void sCompare(int & lo, int & hi, const std::string & op, int n)
{
    if (op == "<") hi = n - 1;
    else if (op == "<=") hi = n;
    else if (op == ">") lo = n + 1;
    else if (op == ">=") lo = n;
    else if (op == "!=") { if (n == lo) lo = n + 1; else if (n == hi) hi = n - 1; }  // only at an end
    else { lo = n; hi = n; }
}

unsigned sQualityMask(const std::string & value, int nLine)
{
    unsigned mask = 0;
    for (const std::string & q : sList(value))
    {
        const char * sz = q.c_str();
        if (!strcasecmp(sz, "inferior") || !strcasecmp(sz, "grey") || !strcasecmp(sz, "gray")) mask |= Q_INFERIOR;
        else if (!strcasecmp(sz, "normal") || !strcasecmp(sz, "white")) mask |= Q_NORMAL;
        else if (!strcasecmp(sz, "magic") || !strcasecmp(sz, "blue")) mask |= Q_MAGIC;
        else if (!strcasecmp(sz, "rare") || !strcasecmp(sz, "yellow")) mask |= Q_RARE;
        else if (!strcasecmp(sz, "legendary") || !strcasecmp(sz, "orange")) mask |= Q_LEGENDARY;
        else if (!strcasecmp(sz, "set") || !strcasecmp(sz, "green")) mask |= Q_SET;
        else fprintf(stderr, "salvage: line %d: unknown quality '%s'\n", nLine, sz);
    }
    return mask;
}

unsigned sHeroMask(const std::string & value, int nLine)
{
    static const struct { const char * sz; unsigned nBits; } kHeroes[] = {
        {"demonhunter", H_CLASS << 0}, {"barbarian", H_CLASS << 1}, {"wizard", H_CLASS << 2}, {"witchdoctor", H_CLASS << 3},
        {"monk", H_CLASS << 4}, {"crusader", H_CLASS << 5}, {"necromancer", H_CLASS << 6}, {"me", H_ME},
        {"ai", H_AI << 1 | H_AI << 2 | H_AI << 3}, {"ai1", H_AI << 1}, {"ai2", H_AI << 2}, {"ai3", H_AI << 3},
    };
    unsigned mask = 0;
    for (const std::string & h : sList(value))
    {
        std::string s;
        for (char c : h) if (c != ' ' && c != '_') s += (char)tolower((unsigned char)c);
        unsigned nBits = 0;
        for (const auto & t : kHeroes) if (s == t.sz) nBits = t.nBits;
        if (!nBits) fprintf(stderr, "salvage: line %d: unknown hero '%s'\n", nLine, h.c_str());
        mask |= nBits;
    }
    return mask;
}

// The bits a hero answers to.
unsigned sHeroBits(const ActorCommonData & tHero)
{
    const PlayerClass eClass = PlayerGetPlayerClass(&tHero);
    const int nAi = D3ModAiHeroOf(PlayerGetByACD(tHero.id));
    return (eClass >= 0 && eClass < 7 ? H_CLASS << eClass : 0u) | (nAi ? H_AI << nAi : H_ME);
}

void sRule(Filter & f, std::string key, std::string op, const std::string & value, int nLine)
{
    std::string k;
    for (char c : key) if (c != ' ' && c != '_') k += (char)tolower((unsigned char)c);
    // The old spellings: "level below = 70", "level at least = 60", "sockets below = 1".
    if (k == "levelbelow" || k == "socketsbelow") { k.resize(k.size() - 5); op = "<"; }
    else if (k == "levelatleast") { k = "level"; op = ">="; }
    if (k.compare(0, 3, "not") == 0 && op == "=") { k = k.substr(3); op = "!="; }
    const bool bNot = op == "!=";
    if (k == "quality" || k == "rarity")
    {
        const unsigned mask = sQualityMask(value, nLine);
        const unsigned all = Q_INFERIOR | Q_NORMAL | Q_MAGIC | Q_RARE | Q_LEGENDARY | Q_SET;
        f.qualities = bNot ? (f.qualities ? f.qualities : all) & ~mask : mask;
    }
    else if (k == "type")
    {
        for (const std::string & t : sList(value)) (bNot ? f.notTypes : f.types).push_back(StringToGBID(t.c_str()));
    }
    else if (k == "affix")
    {
        for (const std::string & a : sList(value)) (bNot ? f.notAffixes : f.affixes).push_back(StringToGBID(a.c_str()));
    }
    else if (k == "class")
    {
        const int n = !strcasecmp(value.c_str(), "mine") ? 1 : !strcasecmp(value.c_str(), "other") ? 2 : 0;
        f.cls = bNot && n ? 3 - n : n;
    }
    else if (k == "hero")
    {
        // A name that is wrong must not turn the block into one for everybody.
        const unsigned mask = sHeroMask(value, nLine);
        f.heroes = mask ? mask : 1u << 31;
        f.bNotHero = bNot && mask;
    }
    else if (k == "level") sCompare(f.levelMin, f.levelMax, op, atoi(value.c_str()));
    else if (k == "sockets") sCompare(f.socketsMin, f.socketsMax, op, atoi(value.c_str()));
    else if (k == "ancient")
    {
        const char * sz = value.c_str();
        f.ancient = !strcasecmp(sz, "only primal") ? 4 : !strcasecmp(sz, "only") ? 3 : !strcasecmp(sz, "primal") ? 2 : sYes(value) ? 1 : 0;
        if (bNot) f.ancient = f.ancient >= 3 ? 0 : 3;
    }
    else if (k == "primal") f.ancient = sYes(value) ? 2 : 1;
    else if (k == "item" || k == "name")
    {
        // A name in the data (Unique_Ring_017_x1) or as shown (Oculus Ring): both are kept, and
        // an item matches either.
        for (const std::string & n : sList(value))
        {
            (bNot ? f.notItems : f.items).push_back(StringToGBID(n.c_str()));
            (bNot ? f.notItemNames : f.itemNames).push_back(sLower(n));
        }
    }
    else if (k == "stat" || k == "stats")
    {
        for (const std::string & n : sList(value))
        {
            int nStat = -1;
            for (int i = 0; i < D3ModLoot::kStatCount; i++)
            {
                if (!strcasecmp(n.c_str(), D3ModLoot::kStats[i].key) || !strcasecmp(n.c_str(), D3ModLoot::kStats[i].label)) nStat = i;
            }
            if (nStat < 0) fprintf(stderr, "salvage: line %d: unknown stat '%s'\n", nLine, n.c_str());
            else (bNot ? f.notStats : f.stats).push_back(nStat);
        }
    }
    else fprintf(stderr, "salvage: line %d: unknown rule '%s'\n", nLine, key.c_str());
}

// Splits "level >= 60" into key, operator and value; false without an operator.
bool sSplit(const std::string & line, std::string & key, std::string & op, std::string & value)
{
    const size_t at = line.find_first_of("<>=!");
    if (at == std::string::npos) return false;
    size_t end = at + 1;
    if (end < line.size() && line[end] == '=') end++;
    key = sTrim(line.substr(0, at));
    op = line.substr(at, end - at);
    value = sTrim(line.substr(end));
    return !key.empty();
}

// A filter file and when it was last read.
struct Watched
{
    explicit Watched(const char * sz) : szFile(sz), tLast((time_t)-1), llSize(-1) {}
    const char * szFile;
    time_t tLast;
    long long llSize;
};

// Reads <save>/<file> into <out> when it changed since the last call; false when it didn't. A
// file that is missing reads as no blocks. <bWishlist>: every block is a Keep block.
bool sReadFile(Watched & tWatched, std::vector<Filter> & filters, bool bWishlist)
{
    const std::string path = std::string(d3_save_dir()) + "/" + tWatched.szFile;
    struct stat st;
    const bool bExists = stat(path.c_str(), &st) == 0;
    const time_t tNow = bExists ? st.st_mtime : 0;
    const long long llSize = bExists ? (long long)st.st_size : -1;
    if (tNow == tWatched.tLast && llSize == tWatched.llSize)
    {
        return false;
    }
    tWatched.tLast = tNow;
    tWatched.llSize = llSize;
    filters.clear();
    FILE * fp = bExists ? fopen(path.c_str(), "r") : NULL;
    if (fp)
    {
        char szLine[1024];
        int nLine = 0;
        while (fgets(szLine, sizeof szLine, fp))
        {
            nLine++;
            std::string line(szLine);
            const size_t hash = line.find('#');
            if (hash != std::string::npos) line.resize(hash);
            line = sTrim(line);
            if (line.empty()) continue;
            if (line[0] == '[')
            {
                Filter f;
                const size_t close = line.find(']');
                f.name = sTrim(line.substr(1, close == std::string::npos ? std::string::npos : close - 1));
                filters.push_back(f);
                continue;
            }
            // "Salvage <name>" or "Keep <name>" starts a block, as Show and Hide do in a
            // Path of Exile filter.
            const size_t space = line.find_first_of(" \t");
            const std::string first = line.substr(0, space);
            const bool bStartsBlock = (!strcasecmp(first.c_str(), "salvage") || !strcasecmp(first.c_str(), "keep")) &&
                                      line.find_first_of("<>=!") == std::string::npos;
            if (bStartsBlock)
            {
                Filter f;
                f.keep = !strcasecmp(first.c_str(), "keep");
                f.name = space == std::string::npos ? first : sTrim(line.substr(space));
                filters.push_back(f);
                continue;
            }
            if (filters.empty())
            {
                filters.push_back(Filter());
                filters.back().name = "(unnamed)";
            }
            Filter & f = filters.back();
            if (!strcasecmp(line.c_str(), "on")) { f.on = true; continue; }
            if (!strcasecmp(line.c_str(), "off")) { f.on = false; continue; }
            std::string key, op, value;
            if (sSplit(line, key, op, value))
            {
                sRule(f, key, op, value, nLine);
            }
            else
            {
                fprintf(stderr, "salvage: %s line %d: no rule in '%s'\n", tWatched.szFile, nLine, line.c_str());
            }
        }
        fclose(fp);
    }
    int nOn = 0;
    for (Filter & f : filters)
    {
        f.keep = f.keep || bWishlist;
        nOn += f.on;
    }
    fprintf(stderr, "salvage: %s %s: %d block(s), %d on\n", tWatched.szFile, bExists ? "read" : "missing", (int)filters.size(), nOn);
    return true;
}

// salvage.txt and wishlist.txt, read again when they change (checked at most every second or so).
void sReadFilters(bool bSalvage, bool bWishlist)
{
    static unsigned s_nTick;
    if (s_nTick++ % 30 != 0)
    {
        return;
    }
    static Watched s_salvage("salvage.txt"), s_wishlist("wishlist.txt");
    std::vector<Filter> filters;
    if (bSalvage && sReadFile(s_salvage, filters, false))
    {
        std::lock_guard<std::mutex> lock(gLock);
        gFilters.swap(filters);
    }
    if (bWishlist && sReadFile(s_wishlist, filters, true))
    {
        std::lock_guard<std::mutex> lock(gLock);
        gWishlist.swap(filters);
    }
}

unsigned sQualityOf(const ActorCommonData & tItem)
{
    if (ItemIsSetItem(tItem.hGB.gbid)) return Q_SET;
    const ItemQualityLevel eIQL = ItemGetQualityLevel(tItem);
    if (eIQL == IQL_LEGENDARY || ItemIsLegendary(tItem.hGB.gbid)) return Q_LEGENDARY;
    if (eIQL == IQL_INFERIOR) return Q_INFERIOR;
    if (eIQL < IQL_MAGIC_AFFIX_START) return Q_NORMAL;
    if (eIQL < IQL_RARE_AFFIX_START || eIQL == IQL_SPECIAL) return Q_MAGIC;
    return Q_RARE;
}

const char * sQualityName(unsigned q)
{
    switch (q)
    {
        case Q_INFERIOR: return "inferior";
        case Q_NORMAL: return "normal";
        case Q_MAGIC: return "magic";
        case Q_RARE: return "rare";
        case Q_LEGENDARY: return "legendary";
        default: return "set";
    }
}



// Every affix on the item, identified or not.
template <typename F>
void sEachAffix(const ActorCommonData & tItem, F fn)
{
    POS pos = tItem.listIdentifiedAffixGBIDs.GetHeadPosition();
    while (pos) fn(tItem.listIdentifiedAffixGBIDs.GetNext(pos));
    pos = tItem.listUnidentifiedAffixGBIDs.GetHeadPosition();
    while (pos) fn(tItem.listUnidentifiedAffixGBIDs.GetNext(pos));
}

bool sHasAffix(const ActorCommonData & tItem, GBID gbid)
{
    bool bHas = false;
    sEachAffix(tItem, [&](GBID g) { bHas = bHas || g == gbid; });
    return bHas;
}

// The stats (bits by kStats index) the item's affixes give.
uint64_t sStatsOf(const ActorCommonData & tItem)
{
    uint64_t bits = 0;
    sEachAffix(tItem, [&](GBID gbidAffix) {
        ScopedItemAffixLockR pdefAffix(gbidAffix);
        if (!pdefAffix) return;
        for (int a = 0; a < 4; a++)
        {
            const Attrib eAttrib = pdefAffix->ptAffixAttributes[a].eAttribute;
            if (eAttrib < 0) continue;
            for (int i = 0; i < D3ModLoot::kStatCount; i++)
            {
                for (Attrib e : kStatAttributes[i])
                {
                    if (e >= 0 && e == eAttrib) bits |= 1ull << i;
                }
            }
        }
    });
    return bits;
}

// The item's name as shown, lower case; kept, as the same few items are asked about each tick.
// Under gLock.
const std::string & sShownName(GBID gbid)
{
    static std::unordered_map<GBID, std::string> s_names;
    auto it = s_names.find(gbid);
    if (it == s_names.end())
    {
        it = s_names.emplace(gbid, sLower(ItemGetDisplayName(gbid).str())).first;
    }
    return it->second;
}

bool sNamed(const ActorCommonData & tItem, const std::vector<GBID> & gbids, const std::vector<std::string> & names)
{
    for (GBID g : gbids) if (g == tItem.hGB.gbid) return true;
    if (names.empty()) return false;
    const std::string & shown = sShownName(tItem.hGB.gbid);
    for (const std::string & n : names) if (n == shown) return true;
    return false;
}

// Whether the block's "hero" line is about this hero. "hero = wizard, ai 1" is either.
bool sForHero(const Filter & f, const ActorCommonData & tHero)
{
    const unsigned nHero = sHeroBits(tHero);
    return !f.heroes || (f.bNotHero ? !(f.heroes & nHero) : (f.heroes & nHero) != 0);
}

bool sMatches(const Filter & f, const ActorCommonData & tItem, const ActorCommonData & tOwner, unsigned q, int nAncient)
{
    if (f.heroes && !sForHero(f, tOwner)) return false;
    if (!f.items.empty() && !sNamed(tItem, f.items, f.itemNames)) return false;
    if (!f.notItems.empty() && sNamed(tItem, f.notItems, f.notItemNames)) return false;
    if (f.qualities ? !(f.qualities & q) : (!f.keep && (q & (Q_LEGENDARY | Q_SET)) != 0)) return false;
    const int nAncientRule = f.ancient >= 0 ? f.ancient : f.keep ? 2 : 0;
    switch (nAncientRule)
    {
        case 0: if (nAncient > 0) return false; break;
        case 1: if (nAncient > 1) return false; break;
        case 3: if (nAncient < 1) return false; break;
        case 4: if (nAncient < 2) return false; break;
        default: break;
    }
    if (!f.types.empty())
    {
        bool bAny = false;
        for (GBID g : f.types) bAny = bAny || ItemIsOfType(tItem.hGB, g);
        if (!bAny) return false;
    }
    for (GBID g : f.notTypes) if (ItemIsOfType(tItem.hGB, g)) return false;
    if (f.cls)
    {
        const bool bMine = ItemMeetsOwnerClassRestrictions(tItem.hGB.gbid, PlayerGetPlayerClass(&tOwner), FALSE) != 0;
        if (bMine != (f.cls == 1)) return false;
    }
    const int nLevel = ItemGetLevelRequirement(tItem.hGB.gbid, &tItem, TRUE);
    if (nLevel < f.levelMin || nLevel > f.levelMax) return false;
    const int nSockets = (int)tItem.AttributesGetInt(ATTRIBUTE_SOCKETS);
    if (nSockets < f.socketsMin || nSockets > f.socketsMax) return false;
    if (!f.affixes.empty())
    {
        bool bAny = false;
        for (GBID g : f.affixes) bAny = bAny || sHasAffix(tItem, g);
        if (!bAny) return false;
    }
    for (GBID g : f.notAffixes) if (sHasAffix(tItem, g)) return false;
    if (!f.stats.empty() || !f.notStats.empty())
    {
        const uint64_t bits = sStatsOf(tItem);
        for (int i : f.stats) if (!(bits & (1ull << i))) return false;
        for (int i : f.notStats) if (bits & (1ull << i)) return false;
    }
    return true;
}

void sLogItem(const ActorCommonData & tItem, unsigned q, int nAncient, const char * szVerdict)
{
    const char * szName = "?";
    {
        ScopedItemDefinitionLockR pdefItem(tItem.hGB.gbid);
        if (pdefItem && pdefItem->tHeader.szName) szName = pdefItem->tHeader.szName;
        std::string types;
        if (pdefItem)
        {
            const ItemType * ptType = ItemsGetItemType(pdefItem->gbidItemType);
            for (; ptType; ptType = ptType->ptParentType)
            {
                ScopedItemTypeDefinitonLockR pdefType(ptType->gbid);
                if (pdefType && pdefType->tHeader.szName)
                {
                    types += types.empty() ? "" : " < ";
                    types += pdefType->tHeader.szName;
                }
            }
        }
        std::string affixes;
        sEachAffix(tItem, [&](GBID gbidAffix) {
            ScopedItemAffixLockR pdefAffix(gbidAffix);
            if (pdefAffix && pdefAffix->tHeader.szName)
            {
                affixes += affixes.empty() ? "" : ", ";
                affixes += pdefAffix->tHeader.szName;
            }
        });
        std::string stats;
        const uint64_t bits = sStatsOf(tItem);
        for (int i = 0; i < D3ModLoot::kStatCount; i++)
        {
            if (bits & (1ull << i))
            {
                stats += stats.empty() ? "" : ", ";
                stats += D3ModLoot::kStats[i].key;
            }
        }
        fprintf(stderr, "salvage: %s: %s (%s), %s%s, level %d, %d socket(s), type %s; affixes %s; stats %s\n", szVerdict, szName,
                ItemGetDisplayName(tItem.hGB.gbid).str(), sQualityName(q), nAncient == 2 ? " primal" : nAncient == 1 ? " ancient" : "",
                ItemGetLevelRequirement(tItem.hGB.gbid, &tItem, TRUE), (int)tItem.AttributesGetInt(ATTRIBUTE_SOCKETS), types.c_str(),
                affixes.empty() ? "none" : affixes.c_str(), stats.empty() ? "none" : stats.c_str());
    }
}

// The Loot Filter page's row for the item's rarity (issue 404): 0 leave it to the game, 1 pick
// it up, 2 pick it up and salvage it. Ancient and primal legendary and set items have rows of
// their own.
int sRarityRow(unsigned q, int nAncient)
{
    const char * szSetting = nAncient >= 2 && (q & (Q_LEGENDARY | Q_SET)) ? "loot_primal"
                           : nAncient == 1 && (q & (Q_LEGENDARY | Q_SET)) ? "loot_ancient"
                           : q == Q_INFERIOR ? "loot_grey"
                           : q == Q_NORMAL ? "loot_white"
                           : q == Q_MAGIC ? "loot_blue"
                           : q == Q_RARE ? "loot_yellow"
                           : q == Q_LEGENDARY ? "loot_legendary"
                           : "loot_set";
    return d3_mod_int(szSetting, 0);
}

bool sAnyRarityRow()
{
    static const char * const s_arRows[] = {"loot_grey", "loot_white", "loot_blue", "loot_yellow", "loot_legendary", "loot_set", "loot_ancient", "loot_primal"};
    for (const char * sz : s_arRows)
    {
        if (d3_mod_int(sz, 0) > 0) return true;
    }
    return false;
}

bool sWishlistOn()
{
    return d3_mod_float("loot_wishlist", -1.0f) != 0.0f;
}

// Whether anything here may salvage an item, so pickups are worth queueing.
bool sAnySalvage()
{
    return d3_mod_int("auto_salvage", 0) > 0 || d3_mod_on("salvage_filters") || sAnyRarityRow();
}

// The wishlist block the item meets, or NULL. Under gLock.
const Filter * sWished(const ActorCommonData & tItem, const ActorCommonData & tOwner, unsigned q, int nAncient)
{
    if (!sWishlistOn()) return NULL;
    for (const Filter & f : gWishlist)
    {
        if (f.on && sMatches(f, tItem, tOwner, q, nAncient)) return &f;
    }
    return NULL;
}

enum Verdict { V_NONE, V_KEEP, V_SALVAGE };

// What the player chose for the item; <why> says which block or row decided.
Verdict sJudge(const ActorCommonData & tItem, const ActorCommonData & tOwner, unsigned q, int nAncient, std::string & why)
{
    why = "nothing matched";
    if (!tItem.IsItem() || !ItemIsEquippable(tItem) || tItem.AttributesGetInt(ATTRIBUTE_TRANSMOG_GBID) != (int32)GBID_NONE)
    {
        why = "not salvageable gear or transmogged";
        return V_KEEP;
    }
    {
        std::lock_guard<std::mutex> lock(gLock);
        if (const Filter * pWish = sWished(tItem, tOwner, q, nAncient))
        {
            why = "wishlist [" + pWish->name + "]";
            return V_KEEP;
        }
        if (d3_mod_on("salvage_filters"))
        {
            for (const Filter & f : gFilters)
            {
                if (f.on && sMatches(f, tItem, tOwner, q, nAncient))
                {
                    why = std::string(f.keep ? "Keep" : "Salvage") + " block [" + f.name + "]";
                    return f.keep ? V_KEEP : V_SALVAGE;
                }
            }
        }
    }
    if (sRarityRow(q, nAncient) >= 2)
    {
        why = "Loot Filter rarity row";
        return V_SALVAGE;
    }
    const int nRow = d3_mod_int("auto_salvage", 0);
    const unsigned rowMask = nRow >= 3 ? (Q_INFERIOR | Q_NORMAL | Q_MAGIC | Q_RARE) : nRow == 2 ? (Q_INFERIOR | Q_NORMAL | Q_MAGIC) : nRow == 1 ? (Q_INFERIOR | Q_NORMAL) : 0;
    if ((rowMask & q) && nAncient == 0)
    {
        why = "Auto salvage row";
        return V_SALVAGE;
    }
    if (sRarityRow(q, nAncient) == 1)
    {
        why = "Loot Filter rarity row";
        return V_KEEP;
    }
    return V_NONE;
}

// True to salvage.
bool sDecide(const ActorCommonData & tItem, const ActorCommonData & tOwner, unsigned q, int nAncient, std::string & why)
{
    return sJudge(tItem, tOwner, q, nAncient, why) == V_SALVAGE;
}

// The overlay's list of legendary and set items (D3ModLootCatalog).
std::mutex gCatalogLock;
std::vector<D3ModLoot::CatalogItem> gCatalog;
std::atomic<int> gCatalogState{0};  // 0 not asked, 1 asked, 2 being built, 3 ready

// A set item names its set; a legendary has a legendary drop weight or family (as cheats.cpp's
// item list tells them).
const char * sCatalogRarity(const ItemDefinition & tItem)
{
    if (tItem.gbidSet != GBID_NONE && tItem.gbidSet != INVALID_GBID) return "set";
    if (tItem.nLegendaryDropWeight > 0 || (tItem.gbidLegendaryFamily != GBID_NONE && tItem.gbidLegendaryFamily != INVALID_GBID) ||
        tItem.eDisplayedQualityLevel == IQL_LEGENDARY)
    {
        return "legendary";
    }
    return "";
}

void sBuildCatalog()
{
    GBHandleList listItems(GBGetHandlePool());
    GBEnumerate(GB_ITEMS, listItems);
    // By name as shown: old copies and other versions of an item share it.
    std::map<std::string, D3ModLoot::CatalogItem> byName;
    std::map<std::string, bool> drops;
    for (POS pos = listItems.GetHeadPosition(); pos;)
    {
        const GBHandle & hItem = listItems.GetNext(pos);
        ScopedItemDefinitionLockR pdefItem(hItem.gbid);
        if (pdefItem == NULL)
        {
            continue;
        }
        const char * szRarity = sCatalogRarity(*pdefItem);
        if (!*szRarity)
        {
            continue;
        }
        const std::string display = ItemGetDisplayName(hItem.gbid).str();
        if (display.empty() || display[0] == '!' || display.find('{') != std::string::npos)
        {
            continue;
        }
        D3ModLoot::CatalogItem & item = byName[display];
        if (item.display.empty())
        {
            item.display = display;
            item.rarity = szRarity;
            item.type = GBIDToString(pdefItem->gbidItemType, (GameBalanceType)1 /* GB_ITEMTYPES */, FALSE).str();
        }
        item.names.push_back(GBIDToString(hItem.gbid, GB_ITEMS, FALSE).str());
        // Only items that still drop (old copies from before 2.0 are kept in the data but never do).
        drops[display] = drops[display] || pdefItem->nLegendaryDropWeight > 0;
    }
    std::vector<D3ModLoot::CatalogItem> items;
    for (auto & entry : byName)
    {
        if (drops[entry.first])
        {
            std::sort(entry.second.names.begin(), entry.second.names.end());
            items.push_back(entry.second);
        }
    }
    fprintf(stderr, "salvage: listed %d legendary and set items for the wishlist\n", (int)items.size());
    std::lock_guard<std::mutex> lock(gCatalogLock);
    gCatalog.swap(items);
    gCatalogState = 3;
}

}  // namespace

// Server thread, right after a hero (or its pet) picks up an item: salvaged at the next update.
void D3ModAutoSalvageQueue(ACDID idACDOwner, ACDID idACDItem)
{
    // What the person picks up while playing an AI hero, such as something handed over, stays.
    if (!sAnySalvage() || D3ModAiHeroOf(PlayerGetByACD(idACDOwner)))
    {
        return;
    }
    std::lock_guard<std::mutex> lock(gLock);
    if (gQueue.size() < 256)
    {
        gQueue.emplace_back(idACDOwner, idACDItem);
    }
}

BOOL D3ModSalvageFromGround(Player & tPlayer, ActorCommonData & tACDItem);  // X/Server/Crafting/SSalvage.cpp patch

// Server thread, when a pickup found no room in the bag (issue 392): an item the player chose to
// salvage is salvaged where it lies, so a full bag doesn't stop auto salvage. true when it was.
bool D3ModAutoSalvageGround(ACDID idACDPickee, ACDID idACDItem)
{
    if (!sAnySalvage())
    {
        return false;
    }
    ActorCommonData * ptPickee = ACDTryToGet(idACDPickee);
    ActorCommonData * ptItem = ACDTryToGet(idACDItem);
    if (!ptPickee || !ptItem || !ptItem->IsItem() || !ptItem->IsInWorld())
    {
        return false;
    }
    // A pet's pickup counts for its owner.
    Player * ptPlayer = PlayerGetByACD(ptPickee->id);
    if (!ptPlayer)
    {
        ptPlayer = ptPickee->GetPetOwnerPlayer();
    }
    ActorCommonData * ptOwner = ptPlayer ? ACDTryToGet(ptPlayer->idPlayerACD) : NULL;
    if (!ptOwner || D3ModAiHeroOf(ptPlayer))
    {
        return false;
    }
    const unsigned q = sQualityOf(*ptItem);
    const int nAncient = (int)ItemGetAncientRank(*ptItem);
    std::string why;
    if (!sDecide(*ptItem, *ptOwner, q, nAncient, why))
    {
        if (sLog()) sLogItem(*ptItem, q, nAncient, ("bag full, kept: " + why).c_str());
        return false;
    }
    if (sLog()) sLogItem(*ptItem, q, nAncient, ("bag full, salvaging off the ground: " + why).c_str());
    if (!D3ModSalvageFromGround(*ptPlayer, *ptItem))
    {
        if (sLog()) sLogItem(*ptItem, q, nAncient, "kept: the game won't salvage it");
        return false;
    }
    return true;
}

namespace {

// AI heroes' loot (setting ai_hero_loot, issue 552). In local co-op the game rolls each drop for one
// player, for that player's class, and puts the hero's id on the item. An AI hero gathers what
// dropped for it and nothing else, and the filter is asked while the item still lies there:
// salvaged, its materials go to the person; kept, it goes in the AI hero's bag. An item that has
// been in a bag before, so was dropped by somebody, is never touched.
struct Lying
{
    uint32 dwNext = 0;     // the game time to look at it (again)
    bool bNoRoom = false;  // it was to be kept, and the bag was full
};
std::unordered_map<int, Lying> gLying;  // by item; server thread

// The person whose AI hero this is.
Player * sPersonOf(const Player & tAi)
{
    Player * ptPerson = NULL;
    for (Player * pt = PlayerGetFirstInGame(); pt; pt = PlayerGetNextInGame(pt))
    {
        if (!D3ModAiHeroOf(pt) && PlayersAreLocalToEachOther(*pt, tAi) && (!ptPerson || pt->nControllerIndex < ptPerson->nControllerIndex))
        {
            ptPerson = pt;
        }
    }
    return ptPerson;
}

// Whether the player set up anything that says what this hero should keep. Without that, "Filter
// only" would salvage every legendary.
bool sHasKeeps(const ActorCommonData & tHero)
{
    if (d3_mod_int("loot_legendary", 0) == 1 || d3_mod_int("loot_set", 0) == 1) return true;
    std::lock_guard<std::mutex> lock(gLock);
    if (sWishlistOn())
    {
        for (const Filter & f : gWishlist) if (f.on && sForHero(f, tHero)) return true;
    }
    if (d3_mod_on("salvage_filters"))
    {
        for (const Filter & f : gFilters) if (f.on && f.keep && sForHero(f, tHero)) return true;
    }
    return false;
}

void sToast(const std::string & text)
{
    fprintf(stderr, "ai heroes: %s\n", text.c_str());
    if (d3_overlay_toast) d3_overlay_toast(text.c_str(), 4.0f);
}

// Whether a hero dropped the item: the game's mark, set by D3ModAiHeroesDropMark, or it has been in
// a bag (a mark that wearing it wipes).
bool sWasDropped(const ActorCommonData & tItem)
{
    return tItem.AttributesGetInt(ATTRIBUTE_NO_AUTO_PICKUP) || tItem.AttributesGetInt(ATTRIBUTE_PICKED_UP_TIME);
}

void sGatherItem(int nHero, ActorCommonData & tHero, Player & tPerson, ActorCommonData & tItem, int nMode, uint32 dwNow, Lying & tLying)
{
    const unsigned q = sQualityOf(tItem);
    const int nAncient = (int)ItemGetAncientRank(tItem);
    const bool bGood = (q & (Q_LEGENDARY | Q_SET)) != 0 || nAncient > 0;
    std::string why;
    Verdict eVerdict = sJudge(tItem, tHero, q, nAncient, why);
    const bool bChosen = eVerdict == V_KEEP;
    PickupResult tResult;
    const bool bRoom = ACDInventoryCanPickup(tHero, tItem, FALSE, &tResult, FALSE, !ACDIsParticipatingInTieredLootRun(tHero)) == PICKUP_RESPONSE_OK;
    if (eVerdict == V_NONE)
    {
        if (bRoom && tResult.tNewLocation.eSlot >= SLOT_PLAYER_BODYSLOT_START && tResult.tNewLocation.eSlot < SLOT_PLAYER_BODYSLOT_END)
        {
            eVerdict = V_KEEP;
            why = "worn in an empty slot";
        }
        else if (nAncient > 0 || (bGood && (nMode < 2 || !sHasKeeps(tHero))))
        {
            eVerdict = V_KEEP;
            why = nAncient > 0 ? "ancient" : nMode < 2 ? "legendary or set" : "nothing says what to keep";
        }
        else
        {
            eVerdict = V_SALVAGE;
            why = "nothing keeps it";
        }
    }
    char szHero[32];
    snprintf(szHero, sizeof szHero, "AI hero %d", nHero);
    if (sLog()) sLogItem(tItem, q, nAncient, (std::string(szHero) + (eVerdict == V_KEEP ? " keeps: " : " salvages: ") + why).c_str());
    const std::string sName = ItemGetDisplayName(tItem.hGB.gbid).str();
    tLying.dwNext = dwNow + 600;
    if (eVerdict == V_SALVAGE)
    {
        D3ModSalvageFromGround(tPerson, tItem);
        return;
    }
    if (!bRoom)
    {
        static uint32 s_dwSaid;
        tLying.bNoRoom = true;
        if ((bGood || bChosen) && (!s_dwSaid || dwNow < s_dwSaid || dwNow - s_dwSaid > 3600))
        {
            s_dwSaid = dwNow;
            sToast(std::string(szHero) + "'s bag is full: " + sName + " stays on the ground");
        }
        return;
    }
    if (SACDInventoryPickup(tHero.id, tItem.id, EFFECT_PLAY_PICKUP_SOUND, TRUE, FALSE, NULL, FALSE, FALSE, FALSE, TRUE) == PICKUP_RESPONSE_OK &&
        (bGood || bChosen))
    {
        sToast(std::string(szHero) + " picked up " + sName);
    }
}

void sGather()
{
    static unsigned s_nTick;
    const int nMode = d3_mod_int("ai_hero_loot", 0);
    if (nMode <= 0 || s_nTick++ % 15 != 0)
    {
        return;
    }
    if (gLying.size() > 500) gLying.clear();
    const uint32 dwNow = GameGetServerTime();
    for (Player * pt = PlayerGetFirstInGame(); pt; pt = PlayerGetNextInGame(pt))
    {
        const int nHero = D3ModAiHeroOf(pt);
        ActorCommonData * ptHero = nHero && D3ModAiHeroGathers(nHero) ? ACDTryToGet(pt->idPlayerACD) : NULL;
        Player * ptPerson = ptHero && ptHero->IsAlive() && ptHero->IsInWorld() ? sPersonOf(*pt) : NULL;
        if (!ptPerson)
        {
            continue;
        }
        std::vector<ACDID> items;
        {
            XPooledDataIDList listACDs(MemoryPoolsGetDATAIDListPool());
            ACDsIntersectSphere(ptHero->GetPlace(), 40.0f, ptHero->id, listACDs, 4);
            for (POS pos = listACDs.GetHeadPosition(); pos;) items.push_back((ACDID)listACDs.GetNext(pos));
        }
        for (ACDID id : items)
        {
            ActorCommonData * ptItem = ACDTryToGet(id);
            if (!ptItem || !ptItem->IsItem() || !ptItem->IsInWorld() || !ItemIsEquippable(*ptItem) || ptItem->GetAssignedHeroID() != pt->uHeroId ||
                sWasDropped(*ptItem) || (ptItem->dwFlags & (1 << ACD_IS_BEING_PICKED_UP)))
            {
                continue;
            }
            Lying & tLying = gLying[(int)id];
            if (!tLying.dwNext || tLying.dwNext > dwNow + 600)
            {
                tLying = Lying();
                tLying.dwNext = dwNow + 60;  // long enough to be seen
            }
            else if (dwNow >= tLying.dwNext)
            {
                sGatherItem(nHero, *ptHero, *ptPerson, *ptItem, nMode, dwNow, tLying);
            }
        }
    }
}

}  // namespace

// Server thread: whether a hero walking over an item leaves it, whatever Pick up everything and the
// rarity rows say: an AI hero takes no loot that way (it would be the person's), and the person's
// hero leaves gear an AI hero is about to gather, unless that one's bag is full.
bool D3ModAiHeroLeaves(const ActorCommonData & tPicker, const ActorCommonData & tItem)
{
    if (D3ModAiHeroOf(PlayerGetByACD(tPicker.id)))
    {
        return true;
    }
    if (d3_mod_int("ai_hero_loot", 0) <= 0 || !ItemIsEquippable(tItem) || sWasDropped(tItem) ||
        !D3ModAiHeroGathers(D3ModAiHeroOfId(tItem.GetAssignedHeroID())))
    {
        return false;
    }
    const auto it = gLying.find((int)tItem.id);
    return it == gLying.end() || !it->second.bNoRoom;
}

// Whether everything a hero drops is marked as dropped (X/Common/ActorInventory.cpp, patched).
bool D3ModAiHeroesDropMark()
{
    return d3_mod_int("ai_heroes", 0) > 0;
}

// Whether an item goes to the hero who picks it up and not to the one it is reserved for
// (sGetPickeeForItem, patched): something handed over to or by an AI hero, or what one left lying
// because its bag was full.
bool D3ModAiHeroHandOver(const ActorCommonData & tItem, const Player * ptOwner, const Player * ptOperator)
{
    if (!ptOwner || !ptOperator || !PlayersAreLocalToEachOther(*ptOwner, *ptOperator) ||
        !(D3ModAiHeroOf(ptOwner) || D3ModAiHeroOf(ptOperator)))
    {
        return false;
    }
    const auto it = gLying.find((int)tItem.id);
    return sWasDropped(tItem) || (it != gLying.end() && it->second.bNoRoom);
}

// Each server update (D3ModCheatsUpdate).
void D3ModAutoSalvageUpdate()
{
    sReadFilters(d3_mod_on("salvage_filters") != 0, sWishlistOn());
    sGather();
    int nAsked = 1;
    if (gCatalogState.compare_exchange_strong(nAsked, 2))
    {
        sBuildCatalog();
    }
    std::vector<std::pair<ACDID, ACDID>> queue;
    {
        std::lock_guard<std::mutex> lock(gLock);
        queue.swap(gQueue);
    }
    for (const auto & entry : queue)
    {
        ActorCommonData * ptOwner = ACDTryToGet(entry.first);
        ActorCommonData * ptItem = ACDTryToGet(entry.second);
        if (!ptOwner || !ptItem || !ptItem->IsItem() || !ptItem->IsInInventory())
        {
            continue;
        }
        // A pet's pickup lands in its owner's bag.
        const ACDID idHolder = ptItem->GetInventoryLocation().idACDContainer;
        ActorCommonData * ptHolder = ACDTryToGet(idHolder);
        Player * ptPlayer = ptHolder ? PlayerGetByACD(ptHolder->id) : NULL;
        if (!ptPlayer)
        {
            continue;
        }
        const unsigned q = sQualityOf(*ptItem);
        const int nAncient = (int)ItemGetAncientRank(*ptItem);
        std::string why;
        if (!sDecide(*ptItem, *ptHolder, q, nAncient, why))
        {
            if (sLog()) sLogItem(*ptItem, q, nAncient, ("kept: " + why).c_str());
            continue;
        }
        if (SalvageCommon::ItemCanSalvage(*ptItem, *ptHolder) != GAMEERROR_NONE)
        {
            if (sLog()) sLogItem(*ptItem, q, nAncient, "kept: the game won't salvage it");
            continue;
        }
        if (sLog()) sLogItem(*ptItem, q, nAncient, ("salvaged: " + why).c_str());
        SSalvage::TrySalvage(*ptPlayer, *ptItem);
    }
}

// Server thread: whether walking over the item picks it up (issue 404): a wished-for item, or
// one whose rarity row says pick up or salvage. Gear only; the patched
// ActorCommonData::AutoPickup asks, for items not dropped by a hero.
bool D3ModLootAutoPickup(const ActorCommonData & tPicker, const ActorCommonData & tItem)
{
    if (!tItem.IsItem() || !ItemIsEquippable(tItem))
    {
        return false;
    }
    const unsigned q = sQualityOf(tItem);
    const int nAncient = (int)ItemGetAncientRank(tItem);
    if (sRarityRow(q, nAncient) > 0)
    {
        return true;
    }
    std::lock_guard<std::mutex> lock(gLock);
    return sWished(tItem, tPicker, q, nAncient) != NULL;
}

void D3ModStatsItemDropped(ACDID idACDPlayer, int nQuality, int nAncient);  // src/mods/stats.cpp

// Server thread, as an item drops for a player (X/Server/Flippies.cpp patch): a message when it
// is on the wishlist, and legendary and set drops count on the Statistics page (issue 442).
void D3ModLootDropped(ACDID idACDPlayer, const ActorCommonData & tItem)
{
    if (tItem.IsItem() && ItemIsEquippable(tItem))
    {
        const unsigned q = sQualityOf(tItem);
        if (q == Q_LEGENDARY || q == Q_SET)
        {
            D3ModStatsItemDropped(idACDPlayer, q == Q_SET ? 2 : 1, (int)ItemGetAncientRank(tItem));
        }
    }
    if (!sWishlistOn() || !tItem.IsItem() || !ItemIsEquippable(tItem))
    {
        return;
    }
    ActorCommonData * ptPlayer = ACDTryToGet(idACDPlayer);
    if (!ptPlayer)
    {
        return;
    }
    const unsigned q = sQualityOf(tItem);
    const int nAncient = (int)ItemGetAncientRank(tItem);
    std::string name;
    {
        std::lock_guard<std::mutex> lock(gLock);
        const Filter * pWish = sWished(tItem, *ptPlayer, q, nAncient);
        if (!pWish)
        {
            return;
        }
        name = pWish->name;
    }
    std::string text = std::string("Wishlist: ") + ItemGetDisplayName(tItem.hGB.gbid).str() +
                       (nAncient >= 2 ? " (primal)" : nAncient == 1 ? " (ancient)" : "") + " dropped!";
    fprintf(stderr, "salvage: %s [%s]\n", text.c_str(), name.c_str());
    if (d3_overlay_toast && d3_mod_float("loot_wishlist_message", -1.0f) != 0.0f)
    {
        d3_overlay_toast(text.c_str(), 6.0f);
    }
}

// Any thread (the overlay's): the list of legendary and set items, once the server has built
// it; asking starts that.
bool D3ModLootCatalog(std::vector<D3ModLoot::CatalogItem> & items)
{
    if (gCatalogState != 3)
    {
        int nNone = 0;
        gCatalogState.compare_exchange_strong(nNone, 1);
        return false;
    }
    std::lock_guard<std::mutex> lock(gCatalogLock);
    items = gCatalog;
    return true;
}
