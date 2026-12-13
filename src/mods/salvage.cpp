// Auto salvage (issue 378): items a hero picks up are salvaged at once, as at the blacksmith,
// when they match what the player chose. Two ways to choose, which add up:
//
//   auto_salvage      (Mods > Gameplay > "Auto salvage") 1 salvages grey and white items, 2 also
//                     blue (magic) ones, 3 also yellow (rare) ones. Legendary and set items are
//                     never salvaged by this row.
//   salvage_filters   (Mods > Gameplay > "Salvage filters") also salvages what any turned-on
//                     filter in <save folder>/salvage.txt matches. The file is read again when it
//                     changes, so filters can be edited and switched while the game runs.
//
// salvage.txt holds any number of named filters. Each starts with its name in brackets; the lines
// under it are its rules, all of which an item must meet:
//
//     # Comments start with #.
//     [Low blues and yellows]
//     on                              # or off: a filter that is off is skipped
//     quality = magic, rare           # inferior, normal, magic, rare, legendary, set
//     level below = 70                # the item's required level is under 70
//
//     [Spare rings for other classes]
//     on
//     quality = legendary
//     type = Ring, Amulet             # the game's item type names; Weapon, Armor, Jewelry,
//                                     # Sword, Helm, Boots... (a type's children count)
//     not type = Belt
//     class = other                   # only items this hero's class can't use (mine: only ones it can)
//     sockets below = 1               # fewer than 1 socket
//     affix = Crit_Damage_Percent     # has any of these affixes (the game's affix names)
//     not affix = Attacks_Per_Second_Percent
//     ancient = yes                   # also ancient and primal items (kept unless a filter says so)
//
// A filter with no quality line matches every quality except legendary and set. Ancient and primal
// items are kept unless the matching filter has "ancient = yes" (or "primal = yes" for primals too).
// Items the game won't salvage (vendor-bought, potions, quest items) and items with a transmog are
// never salvaged. D3_SALVAGE_LOG=1 logs each item picked up, with its type, quality and affix names,
// and what was decided, to help write filters.
//
// How it fits in: ActorCommonData::AutoPickup (X/Common/ActorCommonData.cpp) and sGizmoPickupItem
// (X/Server/SGizmo.cpp), both patched, queue each item a hero picks up. The queue is worked through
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
    unsigned qualities = 0;  // 0: any but legendary and set
    std::vector<GBID> types, notTypes, affixes, notAffixes;
    int cls = 0;             // 1 mine, 2 other
    int levelBelow = 0;      // 0: any
    int levelAtLeast = 0;
    int socketsBelow = -1;   // -1: any
    int ancient = 0;         // 0 keep ancient and primal, 1 salvage ancient, 2 salvage ancient and primal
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

void sRule(Filter & f, std::string key, const std::string & value, int nLine)
{
    for (char & c : key) c = (char)tolower((unsigned char)c);
    std::string k;
    for (char c : key) if (c != ' ' && c != '_') k += c;
    if (k == "quality")
    {
        for (const std::string & q : sList(value))
        {
            const char * sz = q.c_str();
            if (!strcasecmp(sz, "inferior") || !strcasecmp(sz, "grey") || !strcasecmp(sz, "gray")) f.qualities |= Q_INFERIOR;
            else if (!strcasecmp(sz, "normal") || !strcasecmp(sz, "white")) f.qualities |= Q_NORMAL;
            else if (!strcasecmp(sz, "magic") || !strcasecmp(sz, "blue")) f.qualities |= Q_MAGIC;
            else if (!strcasecmp(sz, "rare") || !strcasecmp(sz, "yellow")) f.qualities |= Q_RARE;
            else if (!strcasecmp(sz, "legendary") || !strcasecmp(sz, "orange")) f.qualities |= Q_LEGENDARY;
            else if (!strcasecmp(sz, "set") || !strcasecmp(sz, "green")) f.qualities |= Q_SET;
            else fprintf(stderr, "salvage: line %d: unknown quality '%s'\n", nLine, sz);
        }
    }
    else if (k == "type" || k == "nottype")
    {
        for (const std::string & t : sList(value)) (k == "type" ? f.types : f.notTypes).push_back(StringToGBID(t.c_str()));
    }
    else if (k == "affix" || k == "notaffix")
    {
        for (const std::string & a : sList(value)) (k == "affix" ? f.affixes : f.notAffixes).push_back(StringToGBID(a.c_str()));
    }
    else if (k == "class")
    {
        f.cls = !strcasecmp(value.c_str(), "mine") ? 1 : !strcasecmp(value.c_str(), "other") ? 2 : 0;
    }
    else if (k == "levelbelow") f.levelBelow = atoi(value.c_str());
    else if (k == "levelatleast") f.levelAtLeast = atoi(value.c_str());
    else if (k == "socketsbelow") f.socketsBelow = atoi(value.c_str());
    else if (k == "ancient") f.ancient = sYes(value) ? (f.ancient > 1 ? 2 : 1) : 0;
    else if (k == "primal") f.ancient = sYes(value) ? 2 : (f.ancient > 1 ? 1 : f.ancient);
    else fprintf(stderr, "salvage: line %d: unknown rule '%s'\n", nLine, key.c_str());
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
                f.name = sTrim(line.substr(1, line.find(']') == std::string::npos ? std::string::npos : line.find(']') - 1));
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
            const size_t eq = line.find('=');
            const size_t lt = line.find('<');
            if (eq != std::string::npos)
            {
                sRule(f, sTrim(line.substr(0, eq)), sTrim(line.substr(eq + 1)), nLine);
            }
            else if (lt != std::string::npos)  // "level < 70", "sockets < 1"
            {
                sRule(f, sTrim(line.substr(0, lt)) + " below", sTrim(line.substr(lt + 1)), nLine);
            }
            else
            {
                fprintf(stderr, "salvage: line %d: no '=' in '%s'\n", nLine, line.c_str());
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
    if (f.qualities ? !(f.qualities & q) : (q & (Q_LEGENDARY | Q_SET)) != 0) return false;
    if (nAncient > f.ancient) return false;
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
    if (f.levelBelow > 0 && nLevel >= f.levelBelow) return false;
    if (f.levelAtLeast > 0 && nLevel < f.levelAtLeast) return false;
    if (f.socketsBelow >= 0 && tItem.AttributesGetInt(ATTRIBUTE_SOCKETS) >= f.socketsBelow) return false;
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

// Which filter (or the row) salvages the item; NULL to keep it.
const char * sDecide(const ActorCommonData & tItem, const ActorCommonData & tOwner, unsigned q, int nAncient)
{
    if (!tItem.IsItem() || !ItemIsEquippable(tItem) || tItem.AttributesGetInt(ATTRIBUTE_TRANSMOG_GBID) != (int32)GBID_NONE)
    {
        return NULL;
    }
    const int nRow = d3_mod_int("auto_salvage", 0);
    const unsigned rowMask = nRow >= 3 ? (Q_INFERIOR | Q_NORMAL | Q_MAGIC | Q_RARE) : nRow == 2 ? (Q_INFERIOR | Q_NORMAL | Q_MAGIC) : nRow == 1 ? (Q_INFERIOR | Q_NORMAL) : 0;
    if (rowMask & q)
    {
        return "Auto salvage row";
    }
    if (!d3_mod_on("salvage_filters"))
    {
        return NULL;
    }
    std::lock_guard<std::mutex> lock(gLock);
    for (const Filter & f : gFilters)
    {
        if (f.on && sMatches(f, tItem, tOwner, q, nAncient))
        {
            static std::string s_name;
            s_name = "filter [" + f.name + "]";
            return s_name.c_str();
        }
    }
    return NULL;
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
        const char * szWhy = sDecide(*ptItem, *ptHolder, q, nAncient);
        if (!szWhy)
        {
            if (sLog()) sLogItem(*ptItem, q, nAncient, "kept");
            continue;
        }
        if (SalvageCommon::ItemCanSalvage(*ptItem, *ptHolder) != GAMEERROR_NONE)
        {
            if (sLog()) sLogItem(*ptItem, q, nAncient, "kept (the game won't salvage it)");
            continue;
        }
        if (sLog())
        {
            char szVerdict[256];
            snprintf(szVerdict, sizeof szVerdict, "salvaged by %s", szWhy);
            sLogItem(*ptItem, q, nAncient, szVerdict);
        }
        SSalvage::TrySalvage(*ptPlayer, *ptItem);
    }
}
