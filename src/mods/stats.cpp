// Statistics (issue 442): lifetime counts for each hero played on this machine, shown on the
// F10 overlay's Statistics page (src/host/overlay_stats.cpp) and kept in <save>/statistics.txt.
//
// The counts come from what the game already tells its own (unused on consoles) statistics
// system, SGameStatsPlayerCounterIncrement (patches/X/Server/SGameStats.cpp.patch): damage,
// healing, deaths and who caused them, bounties, rifts, crafting, vendors and so on. Kills come
// from the kill hook the mod scripts use (patches/X/Server/LuaScript/ScriptEvent.cpp.patch),
// which knows the monster's rarity; currency pickups and health globes from
// patches/X/Server/SPlayer.cpp.patch; Greater Rift levels and times from GamePostRiftTime
// (patches/X/Server/LuaScript/ScriptUtil.cpp.patch); legendary drops from the loot filter's
// drop hook (src/mods/salvage.cpp).
//
// Only heroes local to this game's server count: single player, local co-op and the heroes of
// whoever hosts. A hero playing in someone else's game counts nothing, since the game it plays
// runs on the other machine. docs/mods/STATISTICS.md says what each count is.
//
// Everything here runs on the server's thread, except D3ModStatsGet/D3ModStatsReset.

#include "X/Common/ActorCommonData.h"
#include "X/Common/Attributes/FastAttribute.h"
#include "X/Common/Definitions/StringListDefinition.h"
#include "X/Common/Game.h"
#include "X/Common/GlobalSNO.h"
#include "X/Common/Items.h"
#include "X/Common/Monsters.h"
#include "X/Common/Player.h"
#include "X/Common/SNO/SNOFiles.h"
#include "X/Server/SGameStatsSwig.h"
#include "stats.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <map>
#include <mutex>
#include <string>
#include <vector>

extern "C" const char * d3_save_dir(void);  // src/nn/fs/fs.cpp
CRefString PowerGetNameLabel(SNO snoPower);  // X/Common/Powers/PowersCommon.cpp
BOOL ACDIsInTieredLootRun(const ActorCommonData & tACD);  // X/Common/ActorCommonData.cpp
struct ActiveSkillEntry;
const ActiveSkillEntry * SkillKitGetMatchingActiveSkillEntry(const SNO snoSkillKit, const SNO snoPower);  // X/Common/Definitions/SkillKitDefinition.cpp
namespace NephalemRift { BOOL IsTieredRiftActive(); }  // X/Common/NephalemRiftCommon.cpp

namespace {

using D3ModStats::Hero;

const int kSaveEverySeconds = 30;

std::mutex gLock;      // guards everything below that the overlay reads: gHeroes, gLabels, gGeneration
std::mutex gLoadLock;  // the first read of the file, from whichever thread asks first
std::mutex gSaveLock;  // one writer of the file at a time (the server, or a reset from the overlay)
std::map<uint64_t, Hero> gHeroes;
std::map<std::string, std::string> gLabels;
std::map<uint64_t, double> gLastPlayed;  // hero id -> when last in game (seconds since 1970), for the order
unsigned gGeneration = 1;
std::atomic<bool> gLoaded;
std::atomic<bool> gDirty;

// Per player slot, while that player is in game: the hero's counts (null for a hero that
// doesn't count here). Server thread only; set by sWatchPlayers.
Hero * gSlots[MAX_PLAYERS];
// A Greater Rift finished in time for the slot's hero: handing it in to Orek finishes the rift
// quest again afterwards, which must not count as a Nephalem Rift too.
bool gGreaterRiftDone[MAX_PLAYERS];
std::map<std::pair<SNO, SNO>, bool> gActiveSkill;  // (skill kit, power) -> one of the class's skills
std::chrono::steady_clock::time_point gLastUpdate, gLastSave;

std::string sPath()
{
    const char * save = d3_save_dir();
    return std::string(save ? save : ".") + "/statistics.txt";
}

// ---- the file: one line per value, tab separated ----
//   <hero id in hex> <tab> name|class|level|paragon|played <tab> value
//   <hero id in hex> <tab> <count key> <tab> number
//   label <tab> <internal name> <tab> <name in the game's language>

std::vector<std::string> sSplitTabs(const std::string & line)
{
    std::vector<std::string> parts;
    size_t start = 0;
    for (;;)
    {
        const size_t tab = line.find('\t', start);
        parts.push_back(line.substr(start, tab == std::string::npos ? std::string::npos : tab - start));
        if (tab == std::string::npos)
        {
            return parts;
        }
        start = tab + 1;
    }
}

void sLoad()
{
    std::lock_guard<std::mutex> loadLock(gLoadLock);
    if (gLoaded)
    {
        return;
    }
    gLoaded = true;
    FILE * f = fopen(sPath().c_str(), "rb");
    if (!f)
    {
        return;
    }
    std::lock_guard<std::mutex> lock(gLock);
    char buf[1024];
    int nLines = 0;
    while (fgets(buf, sizeof(buf), f))
    {
        std::string line(buf);
        while (!line.empty() && (line.back() == '\n' || line.back() == '\r'))
        {
            line.pop_back();
        }
        if (line.empty() || line[0] == '#')
        {
            continue;
        }
        const std::vector<std::string> parts = sSplitTabs(line);
        if (parts.size() < 3)
        {
            continue;
        }
        if (parts[0] == "label")
        {
            gLabels[parts[1]] = parts[2];
            continue;
        }
        const uint64_t id = strtoull(parts[0].c_str(), NULL, 16);
        if (id == 0)
        {
            continue;
        }
        Hero & tHero = gHeroes[id];
        tHero.id = id;
        if (parts[1] == "name")
            tHero.name = parts[2];
        else if (parts[1] == "class")
            tHero.playerClass = atoi(parts[2].c_str());
        else if (parts[1] == "level")
            tHero.level = atoi(parts[2].c_str());
        else if (parts[1] == "paragon")
            tHero.paragon = atoi(parts[2].c_str());
        else if (parts[1] == "played")
            gLastPlayed[id] = strtod(parts[2].c_str(), NULL);
        else
            tHero.values[parts[1]] = strtod(parts[2].c_str(), NULL);
        nLines++;
    }
    fclose(f);
    gGeneration++;
    fprintf(stderr, "stats: read %d values for %zu heroes from %s\n", nLines, gHeroes.size(), sPath().c_str());
}

// Names with tabs or line ends in them would break the file; they never should, but just in case.
std::string sClean(const std::string & s)
{
    std::string out = s;
    for (char & c : out)
    {
        if (c == '\t' || c == '\n' || c == '\r')
        {
            c = ' ';
        }
    }
    return out;
}

void sSave()
{
    std::lock_guard<std::mutex> saveLock(gSaveLock);
    std::string text = "# NSD3Recomp statistics (F10 > Statistics; docs/mods/STATISTICS.md). Delete this file to start again.\n";
    {
        std::lock_guard<std::mutex> lock(gLock);
        char num[64];
        for (const auto & entry : gHeroes)
        {
            const Hero & h = entry.second;
            char id[32];
            snprintf(id, sizeof(id), "%llx", (unsigned long long)h.id);
            text += std::string(id) + "\tname\t" + sClean(h.name) + "\n";
            text += std::string(id) + "\tclass\t" + std::to_string(h.playerClass) + "\n";
            text += std::string(id) + "\tlevel\t" + std::to_string(h.level) + "\n";
            text += std::string(id) + "\tparagon\t" + std::to_string(h.paragon) + "\n";
            auto played = gLastPlayed.find(h.id);
            if (played != gLastPlayed.end())
            {
                snprintf(num, sizeof(num), "%.0f", played->second);
                text += std::string(id) + "\tplayed\t" + num + "\n";
            }
            for (const auto & v : h.values)
            {
                snprintf(num, sizeof(num), "%.17g", v.second);
                text += std::string(id) + "\t" + sClean(v.first) + "\t" + num + "\n";
            }
        }
        for (const auto & l : gLabels)
        {
            text += "label\t" + sClean(l.first) + "\t" + sClean(l.second) + "\n";
        }
    }
    const std::string path = sPath();
    const std::string temp = path + ".tmp";
    FILE * f = fopen(temp.c_str(), "wb");
    if (!f)
    {
        fprintf(stderr, "stats: can't write %s\n", temp.c_str());
        return;
    }
    const bool ok = fwrite(text.data(), 1, text.size(), f) == text.size();
    if (fclose(f) != 0 || !ok)
    {
        fprintf(stderr, "stats: can't write %s\n", temp.c_str());
        remove(temp.c_str());
        return;
    }
#ifdef _WIN32
    remove(path.c_str());  // rename won't replace a file on Windows
#endif
    if (rename(temp.c_str(), path.c_str()) != 0)
    {
        fprintf(stderr, "stats: can't replace %s\n", path.c_str());
        return;
    }
    gDirty = false;
}

// ---- counting ----

Hero * sHeroOf(const Player * ptPlayer)
{
    if (!ptPlayer || ptPlayer->nPlayerIndex < 0 || ptPlayer->nPlayerIndex >= MAX_PLAYERS)
    {
        return NULL;
    }
    return gSlots[ptPlayer->nPlayerIndex];
}

// Callers hold gLock.
void sAdd(Hero * pHero, const std::string & key, double value)
{
    pHero->values[key] += value;
    gGeneration++;
    gDirty = true;
}

void sMax(Hero * pHero, const std::string & key, double value)
{
    double & d = pHero->values[key];
    if (value > d)
    {
        d = value;
        gGeneration++;
        gDirty = true;
    }
}

// The name of a monster in the game's text language, kept by its internal name.
std::string sMonster(const ActorCommonData & tACD)
{
    const std::string sName = SNOToString(ACTOR_SNO, tACD.snoActor).str();
    if (!gLabels.count(sName))
    {
        CRefString sLabel;
        if (MonsterGetBaseName(tACD.tSNOName, sLabel) && sLabel.str() && sLabel.str()[0])
        {
            gLabels[sName] = sLabel.str();
        }
    }
    return sName;
}

std::string sMonsterBySNO(SNO snoActor)
{
    const std::string sName = SNOToString(ACTOR_SNO, snoActor).str();
    if (!gLabels.count(sName))
    {
        CRefString sLabel;
        if (MonsterGetBaseName(SNOName(ACTOR_SNO, snoActor), sLabel) && sLabel.str() && sLabel.str()[0])
        {
            gLabels[sName] = sLabel.str();
        }
    }
    return sName;
}

// A skill's name, from the game's Powers string list, for the ones that have one.
std::string sPower(SNO snoPower)
{
    const std::string sName = SNOToString(POWER_SNO, snoPower).str();
    if (!gLabels.count(sName))
    {
        const CRefString sLabel = StringListFetch(GlobalSNOGet(GLOBALSNO_STRINGLIST_POWERS), PowerGetNameLabel(snoPower).str());
        const char * sz = sLabel.str();
        if (sz && sz[0] && sz[0] != '!' && sz[0] != '[')
        {
            gLabels[sName] = sz;
        }
    }
    return sName;
}

const char * sRarityKey(int eRarity)
{
    switch (eRarity)
    {
        case MR_CHAMPION: return "champion";
        case MR_RARE: return "rare";
        case MR_RARE_MINION: return "minion";
        case MR_UNIQUE: return "unique";
        case MR_BOSS: return "boss";
        default: return "normal";
    }
}

const char * sCurrencyKey(int eCurrency)
{
    switch (eCurrency)
    {
        case CURRENCY_GOLD: return "gold";
        case CURRENCY_BLOODSHARDS: return "blood_shards";
        case CURRENCY_REUSABLE_PARTS: return "mat.reusable_parts";
        case CURRENCY_ARCANE_DUST: return "mat.arcane_dust";
        case CURRENCY_VEILED_CRYSTAL: return "mat.veiled_crystal";
        case CURRENCY_DEATHS_BREATH: return "mat.deaths_breath";
        case CURRENCY_FORGOTTEN_SOUL: return "mat.forgotten_soul";
        default: return NULL;
    }
}

// Which players count, and their heroes' names, levels and time played. Each update.
void sWatchPlayers(double flSeconds)
{
    Hero * now[MAX_PLAYERS] = {};
    std::lock_guard<std::mutex> lock(gLock);
    for (Player * ptPlayer = PlayerGetFirstInGame(); ptPlayer; ptPlayer = PlayerGetNextInGame(ptPlayer))
    {
        if (!ptPlayer->bIsLocalToServerServerOnly || ptPlayer->uHeroId == 0 || ptPlayer->nPlayerIndex < 0 ||
            ptPlayer->nPlayerIndex >= MAX_PLAYERS)
        {
            continue;
        }
        const uint64_t id = (uint64_t)ptPlayer->uHeroId;
        Hero & h = gHeroes[id];
        h.id = id;
        now[ptPlayer->nPlayerIndex] = &h;
        const std::string sName(ptPlayer->usHeroName, strnlen(ptPlayer->usHeroName, sizeof(ptPlayer->usHeroName)));
        int nLevel = h.level, nParagon = h.paragon;
        if (ActorCommonData * pt = ACDTryToGet(ptPlayer->idPlayerACD))
        {
            nLevel = pt->AttributesGetInt(FastAttribKey(ATTRIBUTE_LEVEL));
            nParagon = pt->AttributesGetInt(FastAttribKey(ATTRIBUTE_ALT_LEVEL));
        }
        const int nClass = (int)PlayerGetPlayerClass(ptPlayer);
        if (sName != h.name || nLevel != h.level || nParagon != h.paragon || nClass != h.playerClass || !h.inGame)
        {
            h.name = sName;
            h.level = nLevel;
            h.paragon = nParagon;
            h.playerClass = nClass;
            h.inGame = true;
            gGeneration++;
            gDirty = true;
        }
        if (flSeconds > 0 && flSeconds < 5)
        {
            // Not dirty on its own: the time is saved with the next count, or every 30 s anyway.
            h.values["seconds"] += flSeconds;
            gGeneration++;
        }
        gLastPlayed[id] = (double)time(NULL);
    }
    for (int i = 0; i < MAX_PLAYERS; i++)
    {
        if (gSlots[i] && gSlots[i] != now[i])
        {
            bool stillHere = false;
            for (Hero * p : now)
            {
                stillHere |= p == gSlots[i];
            }
            if (!stillHere)
            {
                gSlots[i]->inGame = false;
                gGeneration++;
                gDirty = true;
            }
        }
        if (gSlots[i] != now[i])
        {
            gGreaterRiftDone[i] = false;
        }
        gSlots[i] = now[i];
    }
}

}  // namespace

// ---- hooks (server thread) ----

// SGameStatsPlayerCounterIncrement (patches/X/Server/SGameStats.cpp.patch): everything the game
// counts for a player. Called for every hit, so the ones not kept return at once.
void D3ModStatsCounter(const Player * ptPlayer, int eType, int nParam0, int nParam1, float flValue)
{
    Hero * pHero = sHeroOf(ptPlayer);
    if (!pHero)
    {
        return;
    }
    std::lock_guard<std::mutex> lock(gLock);
    switch (eType)
    {
        case STAT_COUNTER_PLAYER_POWER_DAMAGE_DONE_ALL_RUNES:
            sAdd(pHero, "skill_damage/" + sPower((SNO)nParam0), flValue);
            sMax(pHero, "biggest_hit", flValue);
            break;
        case STAT_COUNTER_PLAYER_POWER_USED_ALL_RUNES:
        {
            const std::string sName = sPower((SNO)nParam0);
            if (sName == "DrinkHealthPotion")
            {
                sAdd(pHero, "potions", 1);
                break;
            }
            // Uses are counted for the class's own skills only, not for using an item, opening a
            // door, a town portal and the like.
            ActorCommonData * pt = ACDTryToGet(ptPlayer->idPlayerACD);
            if (!pt)
            {
                break;
            }
            const std::pair<SNO, SNO> key(pt->GetSkillKit(), (SNO)nParam0);
            auto it = gActiveSkill.find(key);
            if (it == gActiveSkill.end())
            {
                it = gActiveSkill.insert(std::make_pair(key, SkillKitGetMatchingActiveSkillEntry(key.first, key.second) != NULL)).first;
            }
            if (it->second)
            {
                sAdd(pHero, "skill_uses/" + sName, 1);
            }
            break;
        }
        case STAT_COUNTER_PLAYER_DAMAGE_DONE_TOTAL: sAdd(pHero, "damage_done", flValue); break;
        case STAT_COUNTER_PLAYER_POWER_HIT: sAdd(pHero, "hits", 1); break;
        case STAT_COUNTER_PLAYER_POWER_CRIT: sAdd(pHero, "crits", 1); break;
        case STAT_COUNTER_PLAYER_DAMAGE_TAKEN_TOTAL: sAdd(pHero, "damage_taken", flValue); break;
        case STAT_COUNTER_PLAYER_HEALING_RECEIVED_TOTAL: sAdd(pHero, "healing_received", flValue); break;
        case STAT_COUNTER_PLAYER_KILLED_IN_WORLD: sAdd(pHero, "deaths", 1); break;
        case STAT_COUNTER_PLAYER_KILLED_BY_MONSTER: sAdd(pHero, "death_by/" + sMonsterBySNO((SNO)nParam0), 1); break;
        case STAT_COUNTER_PLAYER_BOUNTY_COMPLETED_ALL: sAdd(pHero, "bounties", 1); break;
        case STAT_COUNTER_PLAYER_QUEST_COMPLETED:
            if ((SNO)nParam0 == GlobalSNOGet(GLOBALSNO_QUEST_DUNGEONFINDER))
            {
                // Greater Rifts finish this quest too; those are counted with their level and time
                // by D3ModStatsGreaterRift instead.
                ActorCommonData * pt = ACDTryToGet(ptPlayer->idPlayerACD);
                bool & bGreater = gGreaterRiftDone[ptPlayer->nPlayerIndex];
                if (!bGreater && !NephalemRift::IsTieredRiftActive() && (!pt || !ACDIsInTieredLootRun(*pt)))
                {
                    sAdd(pHero, "rifts", 1);
                }
                bGreater = false;
            }
            break;
        case STAT_COUNTER_PLAYER_ITEM_SALVAGED: sAdd(pHero, "salvaged", 1); break;
        case STAT_COUNTER_PLAYER_RECIPE_CRAFTED: sAdd(pHero, "crafted", 1); break;
        case STAT_COUNTER_PLAYER_CUBE_RECIPE_USED: sAdd(pHero, "cube", 1); break;
        case STAT_COUNTER_PLAYER_ITEM_LEGENDARY_GEM_UPGRADED: sAdd(pHero, "gem_upgrades", flValue); break;
        case STAT_COUNTER_PLAYER_ENCHANTED_ITEM: sAdd(pHero, "enchanted", 1); break;
        case STAT_COUNTER_PLAYER_TRANSMOGGED_ITEM: sAdd(pHero, "transmogs", 1); break;
        case STAT_COUNTER_PLAYER_ITEM_BOUGHT: sAdd(pHero, "bought", 1); break;
        case STAT_COUNTER_PLAYER_ITEM_VENDORED: sAdd(pHero, "sold", 1); break;
        default: break;
    }
}

// As a monster dies (the kill hook in patches/X/Server/LuaScript/ScriptEvent.cpp.patch): counted
// for the hero who landed the blow, by its rarity and by monster.
void D3ModStatsOnKill(ACDID idACDVictim, ACDID idACDKiller)
{
    ActorCommonData * pt = ACDTryToGet(idACDVictim);
    if (!pt || !pt->IsMonster() || !pt->IsMonsterTeam())
    {
        return;
    }
    Hero * pHero = sHeroOf(ACDGetControllingPlayer(idACDKiller));
    if (!pHero)
    {
        return;
    }
    std::lock_guard<std::mutex> lock(gLock);
    const char * szRarity = sRarityKey((int)pt->eMonsterRarity);
    sAdd(pHero, "kills", 1);
    sAdd(pHero, std::string("kills.") + szRarity, 1);
    const std::string sName = sMonster(*pt);
    sAdd(pHero, std::string("kill.") + szRarity + "/" + sName, 1);
    if (sName.find("treasureGoblin") != std::string::npos)
    {
        sAdd(pHero, "goblins", 1);
    }
}

// SPlayerRecordCurrencyPickedUp (patches/X/Server/SPlayer.cpp.patch): gold, blood shards and
// crafting materials, as picked up.
void D3ModStatsCurrency(ACDID idACDPlayer, uint64 uAmount, int eCurrency)
{
    Hero * pHero = sHeroOf(PlayerGetByACD(idACDPlayer));
    const char * szKey = sCurrencyKey(eCurrency);
    if (!pHero || !szKey)
    {
        return;
    }
    std::lock_guard<std::mutex> lock(gLock);
    sAdd(pHero, szKey, (double)uAmount);
}

// SPlayerRecordHealthGlobePickedUp (likewise).
void D3ModStatsHealthGlobe(ACDID idACDPlayer)
{
    Hero * pHero = sHeroOf(PlayerGetByACD(idACDPlayer));
    if (!pHero)
    {
        return;
    }
    std::lock_guard<std::mutex> lock(gLock);
    sAdd(pHero, "health_globes", 1);
}

// GamePostRiftTime (patches/X/Server/LuaScript/ScriptUtil.cpp.patch): a Greater Rift finished in
// time, for every hero in it. Level 1 and up; the time in milliseconds.
void D3ModStatsGreaterRift(Player * ptPlayer, int nLevel, int nMilliseconds)
{
    Hero * pHero = sHeroOf(ptPlayer);
    if (!pHero || nLevel <= 0)
    {
        return;
    }
    std::lock_guard<std::mutex> lock(gLock);
    gGreaterRiftDone[ptPlayer->nPlayerIndex] = true;
    sAdd(pHero, "greater_rifts", 1);
    const double flBest = pHero->values.count("greater_rift_best") ? pHero->values["greater_rift_best"] : 0;
    if (nLevel > flBest)
    {
        pHero->values["greater_rift_best"] = nLevel;
        pHero->values["greater_rift_best_ms"] = nMilliseconds;
    }
    else if (nLevel == flBest && nMilliseconds > 0 &&
             (pHero->values["greater_rift_best_ms"] <= 0 || nMilliseconds < pHero->values["greater_rift_best_ms"]))
    {
        pHero->values["greater_rift_best_ms"] = nMilliseconds;
    }
    gGeneration++;
    gDirty = true;
}

// As an item drops for a player (D3ModLootDropped, src/mods/salvage.cpp). nQuality: 0 other,
// 1 legendary, 2 set; nAncient: 0, 1 ancient, 2 primal.
void D3ModStatsItemDropped(ACDID idACDPlayer, int nQuality, int nAncient)
{
    Hero * pHero = sHeroOf(ACDGetControllingPlayer(idACDPlayer));
    if (!pHero || nQuality <= 0)
    {
        return;
    }
    std::lock_guard<std::mutex> lock(gLock);
    sAdd(pHero, nQuality == 2 ? "set_items" : "legendaries", 1);
    if (nAncient == 1)
    {
        sAdd(pHero, "ancients", 1);
    }
    else if (nAncient >= 2)
    {
        sAdd(pHero, "primals", 1);
    }
}

// Each server update (D3ModCheatsUpdate, src/mods/cheats.cpp).
void D3ModStatsUpdate()
{
    static bool s_started;
    if (!s_started)
    {
        s_started = true;
        sLoad();
        gLastUpdate = gLastSave = std::chrono::steady_clock::now();
    }
    const auto tNow = std::chrono::steady_clock::now();
    const double flSeconds = std::chrono::duration<double>(tNow - gLastUpdate).count();
    gLastUpdate = tNow;
    const bool bWasPlaying = gSlots[0] || gSlots[1] || gSlots[2] || gSlots[3];
    sWatchPlayers(flSeconds);
    const bool bPlaying = gSlots[0] || gSlots[1] || gSlots[2] || gSlots[3];
    if (bPlaying)
    {
        gDirty = true;  // the time played
    }
    if (gDirty && ((bWasPlaying && !bPlaying) || tNow - gLastSave >= std::chrono::seconds(kSaveEverySeconds)))
    {
        gLastSave = tNow;
        sSave();
    }
}

// ---- the overlay (any thread) ----

bool D3ModStatsGet(D3ModStats::Snapshot & snapshot)
{
    sLoad();  // at the main menu too, before any game has started
    std::lock_guard<std::mutex> lock(gLock);
    if (snapshot.generation == gGeneration && !snapshot.file.empty())
    {
        return false;
    }
    snapshot.generation = gGeneration;
    snapshot.file = sPath();
    snapshot.labels = gLabels;
    snapshot.heroes.clear();
    std::vector<std::pair<double, const Hero *>> order;
    for (const auto & entry : gHeroes)
    {
        auto played = gLastPlayed.find(entry.first);
        order.push_back({entry.second.inGame ? 1e300 : played != gLastPlayed.end() ? played->second : 0.0, &entry.second});
    }
    std::stable_sort(order.begin(), order.end(),
                     [](const std::pair<double, const Hero *> & a, const std::pair<double, const Hero *> & b) { return a.first > b.first; });
    for (const auto & o : order)
    {
        snapshot.heroes.push_back(*o.second);
    }
    return true;
}

// From the overlay's thread, at once. Heroes playing now keep their entry (the server's hooks
// hold it), emptied; the others go.
void D3ModStatsReset()
{
    sLoad();
    {
        std::lock_guard<std::mutex> lock(gLock);
        for (auto it = gHeroes.begin(); it != gHeroes.end();)
        {
            if (it->second.inGame)
            {
                it->second.values.clear();
                ++it;
            }
            else
            {
                gLastPlayed.erase(it->first);
                it = gHeroes.erase(it);
            }
        }
        gGeneration++;
        gDirty = true;
    }
    fprintf(stderr, "stats: all counts reset\n");
    sSave();
}
