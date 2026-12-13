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
#include "X/Common/ActorCommonData.h"
#include "X/Common/ActorInventory.h"
#include "X/Common/Crafting/Salvage.h"
#include "X/Common/Definitions/GameBalanceDefinition.h"
#include "X/Common/GameBalance.h"
#include "X/Common/Items.h"
#include "X/Common/Player.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#include <mutex>
#include <string>
#include <vector>

extern "C" const char * d3_save_dir(void);  // src/nn/fs/fs.cpp
namespace SSalvage { BOOL TrySalvage(Player & tPlayer, ActorCommonData & tACDItem); }  // X/Server/Crafting/SSalvage.cpp
BOOL ItemMeetsOwnerClassRestrictions(const GBID gbidItem, const PlayerClass ePlayerClass, BOOL bCheckLegendaryClassDropWeight);  // X/Common/Items.cpp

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
};

std::mutex gLock;
std::vector<std::pair<ACDID, ACDID>> gQueue;  // (owner, item)
std::vector<Filter> gFilters;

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
    else if (k == "level") sCompare(f.levelMin, f.levelMax, op, atoi(value.c_str()));
    else if (k == "sockets") sCompare(f.socketsMin, f.socketsMax, op, atoi(value.c_str()));
    else if (k == "ancient")
    {
        const char * sz = value.c_str();
        f.ancient = !strcasecmp(sz, "only primal") ? 4 : !strcasecmp(sz, "only") ? 3 : !strcasecmp(sz, "primal") ? 2 : sYes(value) ? 1 : 0;
        if (bNot) f.ancient = f.ancient >= 3 ? 0 : 3;
    }
    else if (k == "primal") f.ancient = sYes(value) ? 2 : 1;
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

// salvage.txt, read again when it changes (checked at most every second or so).
void sReadFilters()
{
    static unsigned s_nTick;
    if (s_nTick++ % 30 != 0)
    {
        return;
    }
    static time_t s_tLast = (time_t)-1;
    static long long s_llSize = -1;
    const std::string path = std::string(d3_save_dir()) + "/salvage.txt";
    struct stat st;
    const bool bExists = stat(path.c_str(), &st) == 0;
    const time_t tNow = bExists ? st.st_mtime : 0;
    const long long llSize = bExists ? (long long)st.st_size : -1;
    if (tNow == s_tLast && llSize == s_llSize)
    {
        return;
    }
    s_tLast = tNow;
    s_llSize = llSize;
    std::vector<Filter> filters;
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
                fprintf(stderr, "salvage: line %d: no rule in '%s'\n", nLine, line.c_str());
            }
        }
        fclose(fp);
    }
    int nOn = 0;
    for (const Filter & f : filters) nOn += f.on;
    fprintf(stderr, "salvage: %s: %d filter(s), %d on\n", bExists ? "salvage.txt read" : "no salvage.txt", (int)filters.size(), nOn);
    std::lock_guard<std::mutex> lock(gLock);
    gFilters.swap(filters);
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

bool sHasAffix(const ActorCommonData & tItem, GBID gbid)
{
    POS pos = tItem.listIdentifiedAffixGBIDs.GetHeadPosition();
    while (pos)
    {
        if (tItem.listIdentifiedAffixGBIDs.GetNext(pos) == gbid) return true;
    }
    return false;
}

bool sMatches(const Filter & f, const ActorCommonData & tItem, const ActorCommonData & tOwner, unsigned q, int nAncient)
{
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
        POS pos = tItem.listIdentifiedAffixGBIDs.GetHeadPosition();
        while (pos)
        {
            ScopedItemAffixLockR pdefAffix(tItem.listIdentifiedAffixGBIDs.GetNext(pos));
            if (pdefAffix && pdefAffix->tHeader.szName)
            {
                affixes += affixes.empty() ? "" : ", ";
                affixes += pdefAffix->tHeader.szName;
            }
        }
        fprintf(stderr, "salvage: %s: %s, %s%s, level %d, %d socket(s), type %s; affixes %s\n", szVerdict, szName, sQualityName(q),
                nAncient == 2 ? " primal" : nAncient == 1 ? " ancient" : "", ItemGetLevelRequirement(tItem.hGB.gbid, &tItem, TRUE),
                (int)tItem.AttributesGetInt(ATTRIBUTE_SOCKETS), types.c_str(), affixes.empty() ? "none" : affixes.c_str());
    }
}

// True to salvage; <why> says which block or row decided.
bool sDecide(const ActorCommonData & tItem, const ActorCommonData & tOwner, unsigned q, int nAncient, std::string & why)
{
    why = "nothing matched";
    if (!tItem.IsItem() || !ItemIsEquippable(tItem) || tItem.AttributesGetInt(ATTRIBUTE_TRANSMOG_GBID) != (int32)GBID_NONE)
    {
        why = "not salvageable gear or transmogged";
        return false;
    }
    if (d3_mod_on("salvage_filters"))
    {
        std::lock_guard<std::mutex> lock(gLock);
        for (const Filter & f : gFilters)
        {
            if (f.on && sMatches(f, tItem, tOwner, q, nAncient))
            {
                why = std::string(f.keep ? "Keep" : "Salvage") + " block [" + f.name + "]";
                return !f.keep;
            }
        }
    }
    const int nRow = d3_mod_int("auto_salvage", 0);
    const unsigned rowMask = nRow >= 3 ? (Q_INFERIOR | Q_NORMAL | Q_MAGIC | Q_RARE) : nRow == 2 ? (Q_INFERIOR | Q_NORMAL | Q_MAGIC) : nRow == 1 ? (Q_INFERIOR | Q_NORMAL) : 0;
    if ((rowMask & q) && nAncient == 0)
    {
        why = "Auto salvage row";
        return true;
    }
    return false;
}

}  // namespace

// Server thread, right after a hero (or its pet) picks up an item: salvaged at the next update.
void D3ModAutoSalvageQueue(ACDID idACDOwner, ACDID idACDItem)
{
    if (d3_mod_int("auto_salvage", 0) <= 0 && !d3_mod_on("salvage_filters"))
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
    if (d3_mod_int("auto_salvage", 0) <= 0 && !d3_mod_on("salvage_filters"))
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
    if (!ptOwner)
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

// Each server update (D3ModCheatsUpdate).
void D3ModAutoSalvageUpdate()
{
    if (d3_mod_on("salvage_filters"))
    {
        sReadFilters();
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
