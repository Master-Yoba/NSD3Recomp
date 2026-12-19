// Rift maps (issue 507): which maps Nephalem and Greater Rifts can use, chosen on the Mods
// menu's World and events page (Nephalem Rift Maps, Greater Rift Maps; rows in mod_rows.h).
//
// A rift's floors come from a DungeonFinder table (X/Server/Definitions/DungeonFinderDefinition.cpp):
// X1_DungeonFinderEngine for Nephalem Rifts, X1_DungeonFinderEngine_GreaterRift for Greater
// Rifts. Each entry is a map (a tileset world) with a weight for the first floor and a list of
// weighted transitions to the maps a later floor can be. Both copies of 2.7.7 (PS4 and Switch)
// hold the same tables:
//   - Nephalem Rifts: 148 entries in 66 maps (with their small and large variants). Every map but one
//     can come up: Pandemonium Fortress, Fortress Islands, Battlefields, Festering Woods and
//     Desert only as a later floor. X1_LR_Tileset_Monster_Prototypes, a developers' test map,
//     is never reached and has no row.
//   - Greater Rifts: 55 entries in 37 maps. Aqueducts, Sewers, Ice Caves, Catacombs and Spider
//     Caves weigh nothing, first floor or later, so Greater Rifts never use them.
//
// Settings (comma-separated map keys, sMapKey): rift_maps_off (Nephalem Rift maps turned off),
// grift_maps_off and grift_maps_on (Greater Rift maps turned off, and maps the table leaves out
// turned on). Before a rift's first floor is picked (the DungeonFinderPickLevel patch), the
// table's weights are set from the game's own and these: a map turned off weighs nothing as a
// first floor and as every transition to it; a map turned on that weighs nothing gets the
// table's middle weight (first floor) and middle transition weight (later floors). If only maps
// that come up as a later floor are left (Desert, say), they get the middle weight as a first
// floor too. With every map off, the game's own weights are used. Changes apply to the next rift.
// The tables are found by number (GlobalSNO): the data has no names for this group.
#include "X/Common/GlobalSNO.h"
#include "X/Common/SNO/SNOFiles.h"
#include "X/Server/Definitions/DungeonFinderDefinition.h"

#include <algorithm>
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

void DungeonFinderRefreshTotalWeights(DungeonFinderDefinition * ptDefDungeonFinder);  // DungeonFinderDefinition.cpp

namespace {

// A map's key: its tileset's name after "LR_Tileset_", without its size and variant
// ("_Small", "_Large", "_ExtraLarge", "_GR", "_GG"), "Exterior_"/"InteriorGrift_" and "DRLG".
// X1_LR_Tileset_Keep_Forge_Small -> Keep_Forge, px_LR_Tileset_Exterior_TristramFieldsDRLG_Small_GR
// -> TristramFields. Both Udder Chaos tables (the cow rift) are UdderChaos.
std::string sMapKey(const char * szWorld)
{
    const char * szAt = strstr(szWorld, "LR_Tileset_");
    std::string s = szAt ? szAt + strlen("LR_Tileset_") : szWorld;
    if (s.find("UdderChaos") != std::string::npos)
    {
        return "UdderChaos";
    }
    auto strip = [&s](const char * szEnd) {
        const size_t n = strlen(szEnd);
        if (s.size() > n && s.compare(s.size() - n, n, szEnd) == 0)
        {
            s.resize(s.size() - n);
            return true;
        }
        return false;
    };
    strip("_GG");
    strip("_GR");
    strip("_ExtraLarge") || strip("_Large") || strip("_Small");
    for (const char * szStart : {"Exterior_", "InteriorGrift_"})
    {
        if (s.compare(0, strlen(szStart), szStart) == 0)
        {
            s.erase(0, strlen(szStart));
        }
    }
    strip("DRLG");
    return s;
}

// A table as the game loaded it.
struct Table
{
    const DungeonFinderDefinition * ptDef;
    int32 nLevels;
    SNO snoFirst;
    std::vector<std::string> arKeys;
    std::vector<float> arWeights;                  // each entry's first-floor weight
    std::vector<std::vector<float>> arTransitions;  // each entry's transition weights
    std::vector<char> arUsed;                      // entries the game's weights can reach
    float flMiddleWeight, flMiddleTransition;
    std::string sLast;                             // the choices last applied, for the log
};

std::vector<Table> sgarTables;

float sMiddle(std::vector<float> ar)
{
    if (ar.empty())
    {
        return 1.0f;
    }
    std::sort(ar.begin(), ar.end());
    return ar[ar.size() / 2];
}

Table & sTable(const DungeonFinderDefinition * ptDef)
{
    const int32 nLevels = ptDef->serDungeonFinderLevelTables.ElementCount(sizeof(DungeonFinderLevelTable));
    const SNO snoFirst = nLevels > 0 ? ptDef->arDungeonFinderLevelTables[0].snoWorldTileset : SNO_NONE;
    for (Table & t : sgarTables)
    {
        // A table loaded again in the same place holds the same game data.
        if (t.ptDef == ptDef && t.nLevels == nLevels && t.snoFirst == snoFirst)
        {
            return t;
        }
    }
    Table t;
    t.ptDef = ptDef;
    t.nLevels = nLevels;
    t.snoFirst = snoFirst;
    std::vector<float> arPositive, arPositiveTransitions;
    for (int32 i = 0; i < nLevels; i++)
    {
        const DungeonFinderLevelTable & tLevel = ptDef->arDungeonFinderLevelTables[i];
        t.arKeys.push_back(sMapKey(SNOToString(WORLD_SNO, tLevel.snoWorldTileset).str()));
        t.arWeights.push_back(tLevel.flWeight);
        if (tLevel.flWeight > 0.0f)
        {
            arPositive.push_back(tLevel.flWeight);
        }
        std::vector<float> arTransitions;
        const int32 nTransitions = tLevel.serTransitions.ElementCount(sizeof(WeightedTransition));
        for (int32 j = 0; j < nTransitions; j++)
        {
            arTransitions.push_back(tLevel.arTransitions[j].flWeight);
            if (tLevel.arTransitions[j].flWeight > 0.0f)
            {
                arPositiveTransitions.push_back(tLevel.arTransitions[j].flWeight);
            }
        }
        t.arTransitions.push_back(arTransitions);
    }
    // Reachable: a first floor, or a later floor from a reachable entry.
    t.arUsed.assign(nLevels, 0);
    for (int32 i = 0; i < nLevels; i++)
    {
        t.arUsed[i] = t.arWeights[i] > 0.0f;
    }
    for (bool bMore = true; bMore;)
    {
        bMore = false;
        for (int32 i = 0; i < nLevels; i++)
        {
            const DungeonFinderLevelTable & tLevel = ptDef->arDungeonFinderLevelTables[i];
            for (int32 j = 0; t.arUsed[i] && j < (int32)t.arTransitions[i].size(); j++)
            {
                for (int32 k = 0; t.arTransitions[i][j] > 0.0f && k < nLevels; k++)
                {
                    if (!t.arUsed[k] && ptDef->arDungeonFinderLevelTables[k].snoWorldTileset == tLevel.arTransitions[j].snoNextWorld)
                    {
                        t.arUsed[k] = bMore = true;
                    }
                }
            }
        }
    }
    t.flMiddleWeight = sMiddle(arPositive);
    t.flMiddleTransition = sMiddle(arPositiveTransitions);
    sgarTables.push_back(t);
    return sgarTables.back();
}

}  // namespace

// Called by DungeonFinderPickLevel (patched in) before it picks a rift's first floor.
void D3ModRiftMapsApply(const DungeonFinderDefinition * ptDefConst)
{
    if (!ptDefConst)
    {
        return;
    }
    const SNO snoEngine = ptDefConst->tHeader.snoHandle;
    const char * szKind, * szOff, * szOn;
    if (snoEngine == GlobalSNOGet(GLOBALSNO_DUNGEON_FINDER_ENGINE))
    {
        szKind = "Nephalem Rift";
        szOff = "rift_maps_off";
        szOn = NULL;
    }
    else if (snoEngine == GlobalSNOGet(GLOBALSNO_DUNGEON_FINDER_ENGINE_GREATERRIFT))
    {
        szKind = "Greater Rift";
        szOff = "grift_maps_off";
        szOn = "grift_maps_on";
    }
    else
    {
        return;  // challenge rifts and the old event tables keep theirs
    }
    DungeonFinderDefinition * ptDef = const_cast<DungeonFinderDefinition *>(ptDefConst);
    Table & t = sTable(ptDefConst);

    std::vector<char> arOff(t.nLevels), arOn(t.nLevels);
    for (int32 i = 0; i < t.nLevels; i++)
    {
        arOff[i] = d3_mod_has(szOff, t.arKeys[i].c_str()) != 0;
        arOn[i] = !arOff[i] && szOn && d3_mod_has(szOn, t.arKeys[i].c_str()) != 0;
    }
    // Each entry's first-floor weight.
    std::vector<float> arWeight(t.nLevels);
    float flTotal = 0.0f;
    bool bAnyOn = false;
    for (int32 i = 0; i < t.nLevels; i++)
    {
        arWeight[i] = arOff[i] ? 0.0f : (arOn[i] && t.arWeights[i] <= 0.0f) ? t.flMiddleWeight : t.arWeights[i];
        flTotal += arWeight[i];
        bAnyOn = bAnyOn || (!arOff[i] && (t.arUsed[i] || arOn[i]));
    }
    if (flTotal <= 0.0f && bAnyOn)
    {
        // Only maps the game uses as a later floor are left: let them be the first floor too.
        for (int32 i = 0; i < t.nLevels; i++)
        {
            if (!arOff[i] && (t.arUsed[i] || arOn[i]))
            {
                arWeight[i] = t.flMiddleWeight;
                flTotal += arWeight[i];
            }
        }
    }
    const bool bGame = flTotal <= 0.0f;  // every map off: the game's own weights
    for (int32 i = 0; i < t.nLevels; i++)
    {
        DungeonFinderLevelTable & tLevel = ptDef->arDungeonFinderLevelTables[i];
        tLevel.flWeight = bGame ? t.arWeights[i] : arWeight[i];
        const int32 nTransitions = (int32)t.arTransitions[i].size();
        for (int32 j = 0; j < nTransitions; j++)
        {
            WeightedTransition & tTransition = tLevel.arTransitions[j];
            float flWeight = t.arTransitions[i][j];
            // Its target, by tileset (the table's indexes are refreshed below).
            for (int32 k = 0; !bGame && k < t.nLevels; k++)
            {
                if (ptDef->arDungeonFinderLevelTables[k].snoWorldTileset == tTransition.snoNextWorld)
                {
                    flWeight = arOff[k] ? 0.0f : (arOn[k] && flWeight <= 0.0f) ? t.flMiddleTransition : flWeight;
                    break;
                }
            }
            tTransition.flWeight = flWeight;
        }
    }
    // For the log: maps a rift can now reach (a first floor, or a later floor from one).
    std::vector<char> arLive(t.nLevels);
    for (int32 i = 0; i < t.nLevels; i++)
    {
        arLive[i] = ptDef->arDungeonFinderLevelTables[i].flWeight > 0.0f;
    }
    for (bool bMore = true; bMore;)
    {
        bMore = false;
        for (int32 i = 0; i < t.nLevels; i++)
        {
            const DungeonFinderLevelTable & tLevel = ptDef->arDungeonFinderLevelTables[i];
            for (int32 j = 0; arLive[i] && j < (int32)t.arTransitions[i].size(); j++)
            {
                for (int32 k = 0; tLevel.arTransitions[j].flWeight > 0.0f && k < t.nLevels; k++)
                {
                    if (!arLive[k] && ptDef->arDungeonFinderLevelTables[k].snoWorldTileset == tLevel.arTransitions[j].snoNextWorld)
                    {
                        arLive[k] = bMore = true;
                    }
                }
            }
        }
    }
    int32 nOn = 0, nMaps = 0;
    std::string sMaps = ",", sOn = ",";
    for (int32 i = 0; i < t.nLevels; i++)
    {
        const std::string sKey = "," + t.arKeys[i] + ",";
        if (t.arKeys[i] == "Monster_Prototypes")  // the developers' test map has no row
        {
            continue;
        }
        if (sMaps.find(sKey) == std::string::npos)
        {
            sMaps += t.arKeys[i] + ",";
            nMaps++;
        }
        if (arLive[i] && sOn.find(sKey) == std::string::npos)
        {
            sOn += t.arKeys[i] + ",";
            nOn++;
        }
    }
    DungeonFinderRefreshTotalWeights(ptDef);

    const std::string sChoice = std::string(d3_mod_str(szOff)) + "|" + (szOn ? d3_mod_str(szOn) : "");
    if (sChoice != t.sLast)
    {
        t.sLast = sChoice;
        if (bGame)
        {
            fprintf(stderr, "rift maps: every %s map is off, so the game's own list is used\n", szKind);
        }
        else
        {
            fprintf(stderr, "rift maps: %s: %d of %d maps on (off: %s; on: %s)\n", szKind, nOn, nMaps,
                    *d3_mod_str(szOff) ? d3_mod_str(szOff) : "-", szOn && *d3_mod_str(szOn) ? d3_mod_str(szOn) : "-");
        }
    }
}
