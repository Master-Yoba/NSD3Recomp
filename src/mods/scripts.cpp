// Mod scripts (issue #73): players' own Lua scripts, loaded while the game runs, with no
// recompiling. Every <save>/scripts/*.lua file is a script. docs/mods/SCRIPTS.md is the guide
// for players; docs/scripts/ has the examples, which are also written to
// <save>/scripts/examples/ the first time the folder is made.
//
// Where it runs: on the server's thread, from D3ModCheatsUpdate (src/mods/cheats.cpp), once per
// server update, so only on the game that hosts (single player, local co-op, or the host of an
// online game, where scripts reach every hero in it, as the cheat settings do). A guest's own
// scripts do nothing in someone else's game.
//
// Each script gets a lua_State of its own (the game's Lua 5.1, from the decomp's Contrib/lua),
// not the game's own quest-script state, so a broken script can't disturb the game's scripts
// or another script. It has Lua's base, string, table, math and coroutine libraries, without
// dofile, loadfile, load, loadstring, require and string.dump: no io, os, package or debug,
// so a shared script can't read or write files, run programs or load bytecode. Each call into a
// script is protected (lua_pcall), may run at most kMaxInstructions Lua instructions (an endless
// loop is stopped and reported) and the script may hold at most kMaxMemory bytes.
// A script that fails is logged ("scripts: ..." in d3.log), shown on screen, and left
// stopped until its file changes; the game goes on.
//
// The folder is looked at every two seconds: a new or changed file is (re)loaded, a removed
// one stopped. The settings: scripts (Mods: Scripts, "Lua scripts", on unless turned off),
// scripts_messages (whether d3.message and errors show on screen, on unless turned off) and
// scripts_on (the file names turned on in the F10 overlay's Scripts page). A script is off until
// it is ticked there, so dropping a file into the folder never runs it by itself.
//
// What a script sees is the d3 table (the functions below, Lua names in kFunctions) and the
// event functions it defines (kEvents' comments). Actors (heroes, monsters, items) are numbers,
// the game's ACD ids; a function given one that is gone returns nil.
#include "X/Common/ActorCommonData.h"
#include "X/Common/Actors/ActorCollision.h"
#include "X/Common/Attributes/FastAttribute.h"
#include "X/Common/Game.h"
#include "X/Common/GlobalSNO.h"
#include "X/Common/GameCommonData.h"
#include "X/Common/Monsters.h"
#include "X/Common/Player.h"
#include "X/Common/SNO/SNOFiles.h"
#include "X/Common/World.h"
#include "X/Common/WorldPlace.h"
#include "X/Server/LuaScript/ScriptUtil.h"
#include "X/Sigma/MemoryPools.h"
#include "scripts.h"
#include "script_catalog.h"
#include "../host/script_hud.h"
#include <cmath>

#include "Contrib/Contrib/lua/src/lua.h"
#include "Contrib/Contrib/lua/src/lauxlib.h"
#include "Contrib/Contrib/lua/src/lualib.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include <algorithm>
#include <chrono>
#include <map>
#include <mutex>
#include <string>
#include <vector>

BOOL ExperienceGrantDirectly(ActorCommonData & tACDPlayer, const uint64 nExpGranted, const BOOL bNotifyClient,
                             const BOOL bGrantToAllPlayersIfLocal);  // X/Server/Experience.cpp
void ACDsIntersectSphere(const WorldPlace & tPlace, const WorldDistance wdRadius, const ACDID idACDIgnore, XPooledDataIDList & listACDs,
                         uint32 dwSphereTreeFlags);  // X/Common/Actors/ActorCollision.cpp
bool D3ModCheatsRunNow(const char * szLine);  // src/mods/cheats.cpp

extern "C" const char * d3_save_dir(void);                                    // src/nn/fs/fs.cpp
extern "C" __attribute__((weak)) void d3_overlay_toast(const char * szText, float flSeconds);  // src/host/overlay.cpp

namespace {

using D3ModScripts::Listed;

const int kMaxInstructions = 5000000;    // per call into a script
const int kHookEvery = 1000;             // instructions between checks
const size_t kMaxMemory = 64u << 20;     // per script
const unsigned kScanEvery = 120;         // server updates (2 s)
const int kMaxGive = 50;                 // items per d3.give_item
const long long kMaxGold = 100000000000LL;
const float kMaxNearRadius = 300.0f;

struct Script
{
    std::string sName, sPath, sDescription, sError;
    time_t tModified = 0;
    off_t nSize = -1;
    lua_State * L = NULL;
    size_t nMemory = 0;
    int nHooks = 0;
    bool bOff = false;  // turned off: only its description has been read
};

std::vector<Script *> gScripts;
Script * gpCurrent;  // the script being called (the server thread runs one at a time)

std::mutex gListedLock;
std::vector<Listed> gListed;

struct HeroSeen
{
    int nLevel, nParagon;
    SNO snoWorld;
};
std::map<ACDID, HeroSeen> gHeroes;
bool gInGame;
std::chrono::steady_clock::time_point gtGameStart, gtLastUpdate, gtLastSecond;

struct Kill
{
    ACDID idVictim, idKiller;
    std::string sName;
    int nRarity, nLevel;
    float x, y, z;
};
std::vector<Kill> gKills;  // from the kill hook, handed to scripts at the next update

bool On()
{
    return d3_mod_float("scripts", -1.0f) != 0.0f;
}

std::string Folder()
{
    return std::string(d3_save_dir()) + "/scripts";
}

void Message(const std::string & sText, float flSeconds)
{
    fprintf(stderr, "scripts: %s\n", sText.c_str());
    if (d3_overlay_toast && d3_mod_float("scripts_messages", -1.0f) != 0.0f)
    {
        d3_overlay_toast(sText.c_str(), flSeconds);
    }
}

// ---- the examples, written once ----

struct Example
{
    const char * szName;
    const char * szText;
};
// script_examples.inc is made by cmake/DecompSources.cmake from docs/scripts/*.lua.
const Example kExamples[] = {
#include "script_examples.inc"
};

void WriteText(const std::string & sPath, const char * szText)
{
    if (FILE * f = fopen(sPath.c_str(), "wb"))
    {
        fputs(szText, f);
        fclose(f);
    }
}

// The folder, with a README and the examples, the first time; after that it is the player's.
void MakeFolder()
{
    static std::mutex lockFolder;
    std::lock_guard<std::mutex> lock(lockFolder);
    const std::string sFolder = Folder();
    struct stat st;
    if (stat(sFolder.c_str(), &st) == 0)
    {
        return;
    }
    mkdir(d3_save_dir(), 0755);
    if (mkdir(sFolder.c_str(), 0755) != 0)
    {
        return;
    }
    const std::string sExamples = sFolder + "/examples";
    mkdir(sExamples.c_str(), 0755);
    WriteText(sFolder + "/README.txt",
              "Mod scripts: the .lua files in this folder that you turn on run while you play.\n"
              "A script is off until you tick it on the Scripts page of the overlay menu (F10, or the\n"
              "controller's two middle buttons together).\n"
              "The examples folder has working scripts: copy one up into this folder, then tick it.\n"
              "A changed file is loaded again within two seconds. Errors go to d3.log and show on screen.\n"
              "The guide, with every function a script can call: docs/mods/SCRIPTS.md in the NSD3Recomp repository.\n");
    for (const Example & t : kExamples)
    {
        WriteText(sExamples + "/" + t.szName, t.szText);
    }
    fprintf(stderr, "scripts: made %s with %d examples\n", sFolder.c_str(), (int)(sizeof kExamples / sizeof kExamples[0]));
}

// ---- running Lua ----

void * Alloc(void * pUser, void * p, size_t nOld, size_t nNew)
{
    Script * pt = (Script *)pUser;
    if (nNew == 0)
    {
        free(p);
        pt->nMemory -= std::min(pt->nMemory, nOld);
        return NULL;
    }
    // Only while the script runs (inside lua_pcall): the arguments pushed before a call must
    // not fail outside its protection.
    if (gpCurrent == pt && nNew > nOld && pt->nMemory + (nNew - nOld) > kMaxMemory)
    {
        return NULL;  // Lua reports "not enough memory"
    }
    void * q = realloc(p, nNew);
    if (q)
    {
        pt->nMemory = pt->nMemory - std::min(pt->nMemory, nOld) + nNew;
    }
    return q;
}

// Every kHookEvery instructions. Raising the error here unwinds only Lua's own (C) frames.
void CountHook(lua_State * L, lua_Debug *)
{
    if (gpCurrent && ++gpCurrent->nHooks > kMaxInstructions / kHookEvery)
    {
        luaL_error(L, "ran too long (an endless loop?)");
    }
}

void Stop(Script & t)
{
    if (t.L)
    {
        lua_close(t.L);
        t.L = NULL;
    }
    t.nMemory = 0;
}

void Failed(Script & t, const char * szWhat, const char * szError)
{
    t.sError = std::string(szWhat) + ": " + (szError ? szError : "unknown error");
    Message(t.sName + " stopped. " + t.sError, 10.0f);
    Stop(t);
}

// Calls the function on the stack's top <nArgs> below with them; false (and the script
// stopped) when it fails.
bool Call(Script & t, int nArgs, const char * szWhat)
{
    gpCurrent = &t;
    t.nHooks = 0;
    const int nResult = lua_pcall(t.L, nArgs, 0, 0);
    gpCurrent = NULL;
    if (nResult != 0)
    {
        const char * szError = lua_tostring(t.L, -1);
        std::string sError = szError ? szError : "unknown error";
        Failed(t, szWhat, sError.c_str());
        return false;
    }
    return true;
}

// Pushes the script's global function <szEvent>; false (nothing pushed) when it has none.
bool PushEvent(Script & t, const char * szEvent)
{
    lua_getfield(t.L, LUA_GLOBALSINDEX, szEvent);
    if (lua_type(t.L, -1) != LUA_TFUNCTION)
    {
        lua_pop(t.L, 1);
        return false;
    }
    return true;
}

// ---- the d3 table ----
// Argument checks come first in each function: luaL_error and the luaL_check* calls
// longjmp, which must not pass a live C++ object.

ActorCommonData * ArgActor(lua_State * L, int n)
{
    if (lua_type(L, n) != LUA_TNUMBER)
    {
        return NULL;
    }
    return ACDTryToGet((ACDID)lua_tointeger(L, n));
}

ActorCommonData * ArgHero(lua_State * L, int n)
{
    ActorCommonData * pt = ArgActor(L, n);
    return pt && ACDIsPlayer(pt->id) ? pt : NULL;
}

int PushName(lua_State * L, SNOGroup eGroup, SNO sno)
{
    char szName[256];
    {
        const CRefString s = SNOToString(eGroup, sno);
        snprintf(szName, sizeof szName, "%s", s.str());
    }
    lua_pushstring(L, szName);  // after the CRefString is gone: this may longjmp
    return 1;
}

int l_heroes(lua_State * L)
{
    lua_createtable(L, 4, 0);
    int n = 0;
    for (Player * pt = PlayerGetFirstInGame(); pt; pt = PlayerGetNextInGame(pt))
    {
        if (ACDTryToGet(pt->idPlayerACD))
        {
            lua_pushinteger(L, (lua_Integer)pt->idPlayerACD);
            lua_rawseti(L, -2, ++n);
        }
    }
    return 1;
}

int l_hero(lua_State * L)
{
    Player * pt = PlayerGetFirstInGame();
    if (pt && ACDTryToGet(pt->idPlayerACD))
    {
        lua_pushinteger(L, (lua_Integer)pt->idPlayerACD);
    }
    else
    {
        lua_pushnil(L);
    }
    return 1;
}

int l_exists(lua_State * L)
{
    lua_pushboolean(L, ArgActor(L, 1) != NULL);
    return 1;
}

int l_is_hero(lua_State * L)
{
    lua_pushboolean(L, ArgHero(L, 1) != NULL);
    return 1;
}

int l_is_monster(lua_State * L)
{
    ActorCommonData * pt = ArgActor(L, 1);
    lua_pushboolean(L, pt && pt->IsMonster() && pt->IsMonsterTeam());
    return 1;
}

int l_is_elite(lua_State * L)
{
    ActorCommonData * pt = ArgActor(L, 1);
    lua_pushboolean(L, pt && pt->IsMonster() && pt->eMonsterRarity != MR_NORMAL && pt->eMonsterRarity != MR_RARE_MINION);
    return 1;
}

int l_is_alive(lua_State * L)
{
    ActorCommonData * pt = ArgActor(L, 1);
    lua_pushboolean(L, pt && pt->IsAlive());
    return 1;
}

int l_name(lua_State * L)
{
    ActorCommonData * pt = ArgActor(L, 1);
    if (!pt)
    {
        lua_pushnil(L);
        return 1;
    }
    return PushName(L, ACTOR_SNO, pt->GetActorSNO());
}

int l_world(lua_State * L)
{
    ActorCommonData * pt = ArgActor(L, 1);
    if (!pt)
    {
        lua_pushnil(L);
        return 1;
    }
    return PushName(L, WORLD_SNO, WorldCommonGetWorldSNO(pt->GetPlace().idSWorld));
}

int l_position(lua_State * L)
{
    ActorCommonData * pt = ArgActor(L, 1);
    if (!pt)
    {
        lua_pushnil(L);
        return 1;
    }
    const WorldPlace tPlace = pt->GetPlace();
    lua_pushnumber(L, tPlace.wp.x);
    lua_pushnumber(L, tPlace.wp.y);
    lua_pushnumber(L, tPlace.wp.z);
    return 3;
}

int l_level(lua_State * L)
{
    ActorCommonData * pt = ArgActor(L, 1);
    if (!pt)
    {
        lua_pushnil(L);
        return 1;
    }
    lua_pushinteger(L, pt->AttributesGetInt(FastAttribKey(ATTRIBUTE_LEVEL)));
    return 1;
}

int l_paragon(lua_State * L)
{
    ActorCommonData * pt = ArgHero(L, 1);
    if (!pt)
    {
        lua_pushnil(L);
        return 1;
    }
    lua_pushinteger(L, pt->AttributesGetInt(FastAttribKey(ATTRIBUTE_ALT_LEVEL)));
    return 1;
}

int l_health(lua_State * L)
{
    ActorCommonData * pt = ArgActor(L, 1);
    if (!pt)
    {
        lua_pushnil(L);
        return 1;
    }
    lua_pushnumber(L, pt->GetHitPointsCurrent());
    lua_pushnumber(L, pt->GetHitPointsMaxTotal());
    return 2;
}

// d3.set_health(actor, value): between 1 and the actor's most (a script can't kill with it).
int l_set_health(lua_State * L)
{
    const lua_Number flValue = luaL_checknumber(L, 2);
    ActorCommonData * pt = ArgActor(L, 1);
    if (!pt || !pt->IsAlive())
    {
        lua_pushboolean(L, 0);
        return 1;
    }
    const float flMax = pt->GetHitPointsMaxTotal();
    const float flHP = std::max(1.0f, std::min((float)flValue, flMax));
    lua_pushboolean(L, pt->SetHitPoints(flHP, TRUE, TRUE));
    return 1;
}

// The hero's resource: 1 (or omitted) the primary, 2 the secondary (Discipline, for a Demon Hunter).
bool ArgResource(lua_State * L, ActorCommonData & tACD, int n, ResourceType & eType)
{
    const int nWhich = lua_type(L, n) == LUA_TNUMBER ? (int)lua_tointeger(L, n) : 1;
    eType = nWhich == 2 ? tACD.GetSecondaryResourceType() : tACD.GetPrimaryResourceType();
    return eType >= 0;
}

int l_resource(lua_State * L)
{
    ActorCommonData * pt = ArgHero(L, 1);
    ResourceType eType;
    if (!pt || !ArgResource(L, *pt, 2, eType))
    {
        lua_pushnil(L);
        return 1;
    }
    lua_pushnumber(L, pt->ResourceAttributeGetFloat(ATTRIBUTE_RESOURCE_CUR, eType));
    lua_pushnumber(L, pt->ResourceAttributeGetFloat(ATTRIBUTE_RESOURCE_MAX_TOTAL, eType));
    return 2;
}

int l_set_resource(lua_State * L)
{
    const lua_Number flValue = luaL_checknumber(L, 2);
    ActorCommonData * pt = ArgHero(L, 1);
    ResourceType eType;
    if (!pt || !ArgResource(L, *pt, 3, eType))
    {
        lua_pushboolean(L, 0);
        return 1;
    }
    const float flMax = pt->ResourceAttributeGetFloat(ATTRIBUTE_RESOURCE_MAX_TOTAL, eType);
    pt->ResourceAttributeSetFloat(ATTRIBUTE_RESOURCE_CUR, std::max(0.0f, std::min((float)flValue, flMax)), eType);
    lua_pushboolean(L, 1);
    return 1;
}

int l_gold(lua_State * L)
{
    ActorCommonData * pt = ArgHero(L, 1);
    if (!pt)
    {
        lua_pushnil(L);
        return 1;
    }
    lua_pushnumber(L, (lua_Number)pt->GetCurrencyAmount(CURRENCY_GOLD));
    return 1;
}

// d3.add_gold(hero, n): n may be below 0 to take gold, never below none.
int l_add_gold(lua_State * L)
{
    const lua_Number flAmount = luaL_checknumber(L, 2);
    ActorCommonData * pt = ArgHero(L, 1);
    if (!pt)
    {
        lua_pushboolean(L, 0);
        return 1;
    }
    long long n = (long long)std::max(-(double)kMaxGold, std::min((double)flAmount, (double)kMaxGold));
    n = std::max(n, -(long long)pt->GetCurrencyAmount(CURRENCY_GOLD));
    lua_pushboolean(L, n == 0 || pt->ModifyCurrencyAmount(n, CURRENCY_GOLD, GMR_SCRIPT, FALSE));
    return 1;
}

int l_add_xp(lua_State * L)
{
    const lua_Number flAmount = luaL_checknumber(L, 2);
    ActorCommonData * pt = ArgHero(L, 1);
    if (!pt || flAmount < 1)
    {
        lua_pushboolean(L, 0);
        return 1;
    }
    const uint64 n = (uint64)std::min((double)flAmount, 1.0e15);
    lua_pushboolean(L, ExperienceGrantDirectly(*pt, n, TRUE, FALSE));
    return 1;
}

// d3.give_item(hero, name [, count]): by the item's GameBalance name (<save>/cheats/items.json
// lists them all); returns how many were given.
int l_give_item(lua_State * L)
{
    const char * szName = luaL_checkstring(L, 2);
    const int nCount = std::max(1, std::min((int)luaL_optinteger(L, 3, 1), kMaxGive));
    ActorCommonData * pt = ArgHero(L, 1);
    int nGiven = 0;
    for (int i = 0; pt && i < nCount; i++)
    {
        if (ItemGiveToPlayer(pt->id, szName, NULL, NULL, NULL, NULL, NULL, NULL) == ACDID_INVALID)
        {
            break;
        }
        nGiven++;
    }
    lua_pushinteger(L, nGiven);
    return 1;
}

// An attribute's key from "Name" or "Name#Param" ("Resource_Cur#Fury"); false for an unknown one.
bool AttribKey(const char * szText, FastAttribKey & tKey)
{
    char szName[128];
    snprintf(szName, sizeof szName, "%s", szText);
    char * szParam = strchr(szName, '#');
    if (szParam)
    {
        *szParam++ = 0;
    }
    const int32 eAttrib = StringToAttrib(szName);
    if (eAttrib <= 0)
    {
        return false;
    }
    if (!szParam)
    {
        tKey = FastAttribKey((Attrib)eAttrib);
        return true;
    }
    const int32 nParam = AttribStringToParam((Attrib)eAttrib, szParam);
    if (nParam < 0)
    {
        return false;
    }
    tKey = MakeAttribKey((Attrib)eAttrib, nParam);
    return true;
}

// d3.get(actor, "Attribute_Name[#Param]"): any of the game's attributes, as a number.
int l_get(lua_State * L)
{
    const char * szAttrib = luaL_checkstring(L, 2);
    ActorCommonData * pt = ArgActor(L, 1);
    FastAttribKey tKey;
    if (!pt || !AttribKey(szAttrib, tKey))
    {
        lua_pushnil(L);
        return 1;
    }
    if (KeyGetDataType(tKey) == 0)
    {
        lua_pushnumber(L, pt->AttributesGetFloat(tKey));
    }
    else
    {
        lua_pushinteger(L, pt->AttributesGetInt(tKey));
    }
    return 1;
}

int l_set(lua_State * L)
{
    const char * szAttrib = luaL_checkstring(L, 2);
    const lua_Number flValue = luaL_checknumber(L, 3);
    ActorCommonData * pt = ArgActor(L, 1);
    FastAttribKey tKey;
    if (!pt || !AttribKey(szAttrib, tKey))
    {
        lua_pushboolean(L, 0);
        return 1;
    }
    if (KeyGetDataType(tKey) == 0)
    {
        pt->AttributesSetFloat(tKey, (float)flValue);
    }
    else
    {
        pt->AttributesSetInt(tKey, (int32)flValue);
    }
    lua_pushboolean(L, 1);
    return 1;
}

// d3.monsters_near(actor, radius): the living monsters within radius (feet) of it.
int l_monsters_near(lua_State * L)
{
    const float flRadius = std::max(1.0f, std::min((float)luaL_checknumber(L, 2), kMaxNearRadius));
    ActorCommonData * pt = ArgActor(L, 1);
    lua_createtable(L, 8, 0);
    if (!pt)
    {
        return 1;
    }
    ACDID aFound[256];  // a plain array: lua_rawseti below may longjmp
    int nFound = 0;
    {
        XPooledDataIDList listACDs(MemoryPoolsGetDATAIDListPool());
        ACDsIntersectSphere(pt->GetPlace(), flRadius, pt->id, listACDs, ACTOR_SPHERE_TREE_FLAGS_ALL);
        for (POS pos = listACDs.GetHeadPosition(); pos && nFound < 256;)
        {
            ActorCommonData * ptOther = ACDTryToGet((ACDID)listACDs.GetNext(pos));
            if (ptOther && ptOther->IsMonster() && ptOther->IsMonsterTeam() && ptOther->IsAlive())
            {
                aFound[nFound++] = ptOther->id;
            }
        }
    }
    for (int i = 0; i < nFound; i++)
    {
        lua_pushinteger(L, (lua_Integer)aFound[i]);
        lua_rawseti(L, -2, i + 1);
    }
    return 1;
}

// d3.command(line): a line of <save>/cheats/commands.txt (src/mods/cheats.cpp), for player one.
int l_command(lua_State * L)
{
    const char * szLine = luaL_checkstring(L, 1);
    lua_pushboolean(L, D3ModCheatsRunNow(szLine));
    return 1;
}

// d3.message(text [, seconds]): on screen (unless scripts_messages is off) and in d3.log.
int l_message(lua_State * L)
{
    const char * szText = luaL_checkstring(L, 1);
    const float flSeconds = std::max(1.0f, std::min((float)luaL_optnumber(L, 2, 4.0), 30.0f));
    Message((gpCurrent ? gpCurrent->sName + ": " : std::string()) + szText, flSeconds);
    return 0;
}

// print(...) and d3.log(...): to d3.log, as Lua's print joins them.
int l_print(lua_State * L)
{
    const int n = lua_gettop(L);
    lua_getfield(L, LUA_GLOBALSINDEX, "tostring");  // at n + 1
    for (int i = 1; i <= n; i++)
    {
        if (i > 1)
        {
            lua_pushstring(L, "\t");
        }
        lua_pushvalue(L, n + 1);
        lua_pushvalue(L, i);
        lua_call(L, 1, 1);
        if (!lua_isstring(L, -1))
        {
            return luaL_error(L, "tostring must return a string to print");
        }
    }
    lua_concat(L, lua_gettop(L) - (n + 1));  // none: ""
    const char * szLine = lua_tostring(L, -1);
    fprintf(stderr, "scripts: %s: %s\n", gpCurrent ? gpCurrent->sName.c_str() : "?", szLine ? szLine : "");
    return 0;
}

int l_setting(lua_State * L)
{
    lua_pushstring(L, d3_mod_str(luaL_checkstring(L, 1)));
    return 1;
}

int l_set_setting(lua_State * L)
{
    const char * szName = luaL_checkstring(L, 1);
    const char * szValue = luaL_checkstring(L, 2);
    if (strncmp(szName, "scripts", 7) == 0)
    {
        return luaL_error(L, "scripts can't change the scripts settings");
    }
    d3_mod_set(szName, szValue);
    return 0;
}

int l_time(lua_State * L)
{
    lua_pushnumber(L, gInGame ? std::chrono::duration<double>(std::chrono::steady_clock::now() - gtGameStart).count() : 0.0);
    return 1;
}

int l_difficulty(lua_State * L)
{
    lua_pushinteger(L, GameGetHandicapLevel());
    return 1;
}

// Only populated while the server is in OnHUDUpdate. Do all checks before
// constructing a widget, as a Lua error can longjmp out of this function.
ScriptHUD::Panel * gPanel;

int l_action_bar(lua_State * L)
{
    if (!gPanel || gPanel->actionBar || !gPanel->widgets.empty())
        return luaL_error(L, "action_bar must start an OnHUDUpdate layout");
    gPanel->actionBar = true;
    return 0;
}

int l_skill(lua_State * L)
{
    if (!gPanel || gPanel->widgets.size() >= (gPanel->actionBar ? 6u : 32u))
        return luaL_error(L, "skill outside OnHUDUpdate or panel full");
    double n = luaL_checknumber(L, 1);
    if (!(n >= 1 && n <= 6 && std::floor(n) == n))
        return luaL_error(L, "expected a skill number from 1 to 6");
    ScriptHUD::Widget widget = {};
    widget.slot = int(n);
    gPanel->widgets.push_back(widget);
    return 0;
}

int l_bar(lua_State * L)
{
    if (!gPanel || gPanel->actionBar || gPanel->widgets.size() >= 32)
        return luaL_error(L, "bar needs space in a plain OnHUDUpdate panel");
    const char * label = luaL_checkstring(L, 1);
    float value = luaL_checknumber(L, 2), maximum = luaL_checknumber(L, 3);
    double rgb = luaL_checknumber(L, 4);
    if (!std::isfinite(value) || !std::isfinite(maximum) || !(maximum > 0) || !(rgb >= 0 && rgb <= 0xffffff))
        return luaL_error(L, "invalid meter values");
    ScriptHUD::Widget widget = {};
    snprintf(widget.label, sizeof widget.label, "%s", label);
    widget.value = value;
    widget.maximum = maximum;
    widget.color = int(rgb);
    gPanel->widgets.push_back(widget);
    return 0;
}

const luaL_Reg kFunctions[] = {
    {"heroes", l_heroes},           {"hero", l_hero},
    {"exists", l_exists},           {"is_hero", l_is_hero},
    {"is_monster", l_is_monster},   {"is_elite", l_is_elite},
    {"is_alive", l_is_alive},       {"name", l_name},
    {"world", l_world},             {"position", l_position},
    {"level", l_level},             {"paragon", l_paragon},
    {"health", l_health},           {"set_health", l_set_health},
    {"resource", l_resource},       {"set_resource", l_set_resource},
    {"gold", l_gold},               {"add_gold", l_add_gold},
    {"add_xp", l_add_xp},           {"give_item", l_give_item},
    {"get", l_get},                 {"set", l_set},
    {"monsters_near", l_monsters_near},
    {"command", l_command},         {"message", l_message},
    {"log", l_print},               {"setting", l_setting},
    {"set_setting", l_set_setting}, {"time", l_time},
    {"difficulty", l_difficulty},   {NULL, NULL},
};

// The events a script may define, called with these arguments:
//   OnLoad()                        once the file has run (also after each reload)
//   OnGameStart()                   a game began (heroes are in it)
//   OnGameEnd()                     it ended
//   OnHeroJoin(hero), OnHeroLeave(hero)
//   OnUpdate(seconds)               every server update, with the seconds since the last
//   OnSecond()                      once a second
//   OnKill(monster, killer)         a monster died; monster is a table (id, name, elite,
//                                   rarity, level, x, y, z: the monster itself is gone soon),
//                                   killer the actor that controls what killed it (a hero
//                                   for the hero's pets), or nil
//   OnLevelUp(hero, level)
//   OnParagonUp(hero, paragon)
//   OnWorldChange(hero, world)      the hero arrived in another world (its SNO name)

// ---- loading ----

void Load(Script & t)
{
    Stop(t);
    t.sError.clear();
    std::string sText;
    if (FILE * f = fopen(t.sPath.c_str(), "rb"))
    {
        char buf[4096];
        size_t n;
        while ((n = fread(buf, 1, sizeof buf, f)) > 0 && sText.size() < (4u << 20))
        {
            sText.append(buf, n);
        }
        fclose(f);
    }
    if (sText.size() >= 3 && memcmp(sText.data(), "\xEF\xBB\xBF", 3) == 0)  // Notepad's byte-order mark
    {
        sText.erase(0, 3);
    }
    t.sDescription = D3ScriptCatalog::Description(sText);
    if (!sText.empty() && sText[0] == '\033')
    {
        Failed(t, "loading", "compiled Lua isn't accepted, only source text");
        return;
    }
    t.L = lua_newstate(Alloc, &t);
    if (!t.L)
    {
        Failed(t, "loading", "not enough memory");
        return;
    }
    lua_State * L = t.L;
    lua_sethook(L, CountHook, LUA_MASKCOUNT, kHookEvery);
    static const lua_CFunction kLibs[] = {luaopen_base, luaopen_table, luaopen_string, luaopen_math};
    for (lua_CFunction fn : kLibs)
    {
        lua_pushcfunction(L, fn);
        if (!Call(t, 0, "starting Lua"))
        {
            return;
        }
    }
    static const char * const kRemoved[] = {"dofile", "loadfile", "load", "loadstring", "require", "module", "gcinfo", "newproxy"};
    for (const char * sz : kRemoved)
    {
        lua_pushnil(L);
        lua_setfield(L, LUA_GLOBALSINDEX, sz);
    }
    lua_getfield(L, LUA_GLOBALSINDEX, "string");
    lua_pushnil(L);
    lua_setfield(L, -2, "dump");
    lua_pop(L, 1);
    lua_pushcfunction(L, l_print);
    lua_setfield(L, LUA_GLOBALSINDEX, "print");
    lua_newtable(L);
    for (const luaL_Reg * p = kFunctions; p->name; p++)
    {
        lua_pushcfunction(L, p->func);
        lua_setfield(L, -2, p->name);
    }
    lua_newtable(L);
    lua_pushcfunction(L, l_action_bar);
    lua_setfield(L, -2, "action_bar");
    lua_pushcfunction(L, l_skill);
    lua_setfield(L, -2, "skill");
    lua_pushcfunction(L, l_bar);
    lua_setfield(L, -2, "bar");
    lua_setfield(L, -2, "ui");
    lua_pushstring(L, t.sName.c_str());
    lua_setfield(L, -2, "script");
    lua_setfield(L, LUA_GLOBALSINDEX, "d3");

    const std::string sChunk = "@" + t.sName;
    if (luaL_loadbuffer(L, sText.data(), sText.size(), sChunk.c_str()) != 0)
    {
        const char * szError = lua_tostring(L, -1);
        std::string sError = szError ? szError : "unknown error";
        Failed(t, "loading", sError.c_str());
        return;
    }
    if (!Call(t, 0, "running"))
    {
        return;
    }
    fprintf(stderr, "scripts: loaded %s%s%s\n", t.sName.c_str(), t.sDescription.empty() ? "" : ": ", t.sDescription.c_str());
    if (PushEvent(t, "OnLoad"))
    {
        Call(t, 0, "OnLoad");
    }
    if (t.L && gInGame && PushEvent(t, "OnGameStart"))
    {
        Call(t, 0, "OnGameStart");
    }
}

void WriteStatus()
{
    std::vector<Listed> listed;
    std::string sText = "Mod scripts (" + std::string(On() ? "on" : "off") + "): " + Folder() + "\n";
    for (Script * pt : gScripts)
    {
        const bool bOff = d3_mod_has("scripts_on", pt->sName.c_str()) == 0;
        listed.push_back({pt->sName, pt->sDescription, pt->sError, pt->L != NULL});
        sText += pt->sName + ": " + (pt->L ? "running" : bOff ? "off (tick it on F10's Scripts page)" : !On() ? "scripts are off" : "stopped") +
                 (pt->sError.empty() ? "" : " (" + pt->sError + ")") + "\n";
    }
    {
        std::lock_guard<std::mutex> lock(gListedLock);
        gListed.swap(listed);
    }
    const std::string sPath = Folder() + "/status.txt";
    const std::string sTemp = sPath + ".tmp";
    if (FILE * f = fopen(sTemp.c_str(), "wb"))
    {
        fputs(sText.c_str(), f);
        fclose(f);
        if (rename(sTemp.c_str(), sPath.c_str()) != 0)
        {
            remove(sPath.c_str());
            rename(sTemp.c_str(), sPath.c_str());
        }
    }
}

// The folder's .lua files against the scripts loaded: new and changed ones (re)load.
void Scan()
{
    MakeFolder();
    const bool bOn = On();
    const auto names = D3ScriptCatalog::Names(Folder());
    bool bChanged = false;
    // Gone files stop.
    for (size_t i = 0; i < gScripts.size();)
    {
        if (!std::binary_search(names.begin(), names.end(), gScripts[i]->sName))
        {
            fprintf(stderr, "scripts: %s removed\n", gScripts[i]->sName.c_str());
            Stop(*gScripts[i]);
            delete gScripts[i];
            gScripts.erase(gScripts.begin() + i);
            bChanged = true;
        }
        else
        {
            i++;
        }
    }
    for (const std::string & sName : names)
    {
        Script * pt = NULL;
        for (Script * p : gScripts)
        {
            if (p->sName == sName)
            {
                pt = p;
            }
        }
        if (!pt)
        {
            pt = new Script;
            pt->sName = sName;
            pt->sPath = Folder() + "/" + sName;
            gScripts.push_back(pt);
            bChanged = true;
        }
        struct stat st;
        if (stat(pt->sPath.c_str(), &st) != 0)
        {
            continue;
        }
        const bool bWanted = bOn && d3_mod_has("scripts_on", sName.c_str());
        const bool bFileChanged = st.st_mtime != pt->tModified || st.st_size != pt->nSize;
        if (!bWanted)
        {
            // Read just the description, so the Scripts page says what a script does before
            // it is turned on. Nothing of the file runs.
            if (st.st_mtime != pt->tModified || st.st_size != pt->nSize || pt->L)
            {
                const std::string sDescription = D3ScriptCatalog::ReadDescription(pt->sPath);
                bChanged = bChanged || sDescription != pt->sDescription;
                pt->sDescription = sDescription;
            }
            if (pt->L)
            {
                fprintf(stderr, "scripts: %s turned off\n", sName.c_str());
                Stop(*pt);
                bChanged = true;
            }
            // Remembered so the description is read once; cleared when turned on (below).
            pt->tModified = st.st_mtime;
            pt->nSize = st.st_size;
            pt->bOff = true;
            pt->sError.clear();
            continue;
        }
        if (bFileChanged || pt->bOff)
        {
            pt->bOff = false;
            pt->tModified = st.st_mtime;
            pt->nSize = st.st_size;
            Load(*pt);
            bChanged = true;
        }
    }
    static bool s_bWritten;
    if (bChanged || !s_bWritten)
    {
        s_bWritten = true;
        WriteStatus();
    }
}

void Each(const char * szEvent, void (*fnPush)(lua_State *, const void *), const void * pArg, int nArgs)
{
    for (Script * pt : gScripts)
    {
        if (pt->L && PushEvent(*pt, szEvent))
        {
            if (fnPush)
            {
                fnPush(pt->L, pArg);
            }
            if (!Call(*pt, nArgs, szEvent))
            {
                WriteStatus();
            }
        }
    }
}

void Each(const char * szEvent)
{
    Each(szEvent, NULL, NULL, 0);
}

struct IdAndNumber
{
    ACDID id;
    double fl;
    bool bNumber;
};

void PushIdAndNumber(lua_State * L, const void * p)
{
    const IdAndNumber & t = *(const IdAndNumber *)p;
    lua_pushinteger(L, (lua_Integer)t.id);
    if (t.bNumber)
    {
        lua_pushnumber(L, t.fl);
    }
}

void PushNumber(lua_State * L, const void * p)
{
    lua_pushnumber(L, *(const double *)p);
}

struct IdAndString
{
    ACDID id;
    const char * sz;
};

void PushIdAndString(lua_State * L, const void * p)
{
    const IdAndString & t = *(const IdAndString *)p;
    lua_pushinteger(L, (lua_Integer)t.id);
    lua_pushstring(L, t.sz);
}

void PushKill(lua_State * L, const void * p)
{
    const Kill & t = *(const Kill *)p;
    lua_createtable(L, 0, 8);
    lua_pushinteger(L, (lua_Integer)t.idVictim);
    lua_setfield(L, -2, "id");
    lua_pushstring(L, t.sName.c_str());
    lua_setfield(L, -2, "name");
    lua_pushboolean(L, t.nRarity != MR_NORMAL && t.nRarity != MR_RARE_MINION);
    lua_setfield(L, -2, "elite");
    static const char * const kRarity[] = {"normal", "champion", "rare", "minion", "unique", "hireling", "other", "boss"};
    lua_pushstring(L, t.nRarity >= 0 && t.nRarity < 8 ? kRarity[t.nRarity] : "other");
    lua_setfield(L, -2, "rarity");
    lua_pushinteger(L, t.nLevel);
    lua_setfield(L, -2, "level");
    lua_pushnumber(L, t.x);
    lua_setfield(L, -2, "x");
    lua_pushnumber(L, t.y);
    lua_setfield(L, -2, "y");
    lua_pushnumber(L, t.z);
    lua_setfield(L, -2, "z");
    if (ACDTryToGet(t.idKiller))
    {
        lua_pushinteger(L, (lua_Integer)t.idKiller);
    }
    else
    {
        lua_pushnil(L);
    }
}

// Heroes that came, went, levelled or changed worlds since the last update.
void WatchHeroes()
{
    std::map<ACDID, HeroSeen> now;
    for (Player * ptPlayer = PlayerGetFirstInGame(); ptPlayer; ptPlayer = PlayerGetNextInGame(ptPlayer))
    {
        ActorCommonData * pt = ACDTryToGet(ptPlayer->idPlayerACD);
        if (pt)
        {
            now[pt->id] = {pt->AttributesGetInt(FastAttribKey(ATTRIBUTE_LEVEL)), pt->AttributesGetInt(FastAttribKey(ATTRIBUTE_ALT_LEVEL)),
                           WorldCommonGetWorldSNO(pt->GetPlace().idSWorld)};
        }
    }
    for (const auto & seen : gHeroes)
    {
        if (!now.count(seen.first))
        {
            IdAndNumber t = {seen.first, 0, false};
            Each("OnHeroLeave", PushIdAndNumber, &t, 1);
        }
    }
    for (const auto & hero : now)
    {
        auto it = gHeroes.find(hero.first);
        if (it == gHeroes.end())
        {
            IdAndNumber t = {hero.first, 0, false};
            Each("OnHeroJoin", PushIdAndNumber, &t, 1);
            continue;
        }
        if (hero.second.nLevel > it->second.nLevel)
        {
            IdAndNumber t = {hero.first, (double)hero.second.nLevel, true};
            Each("OnLevelUp", PushIdAndNumber, &t, 2);
        }
        if (hero.second.nParagon > it->second.nParagon)
        {
            IdAndNumber t = {hero.first, (double)hero.second.nParagon, true};
            Each("OnParagonUp", PushIdAndNumber, &t, 2);
        }
        if (hero.second.snoWorld != it->second.snoWorld && hero.second.snoWorld != SNO_NONE)
        {
            const CRefString sWorld = SNOToString(WORLD_SNO, hero.second.snoWorld);
            IdAndString t = {hero.first, sWorld.str()};
            Each("OnWorldChange", PushIdAndString, &t, 2);
        }
    }
    gHeroes.swap(now);
}

}  // namespace

// The kill hook (patches/X/Server/LuaScript/ScriptEvent.cpp.patch), as the game sends
// EVENT_ACTOR_KILLED: noted here, handed to scripts at the next update, outside the game's
// own dispatch.
void D3ModScriptsOnKill(ACDID idACDVictim, ACDID idACDKiller)
{
#ifdef D3_NO_SWITCH
    // Evidence only. Boss identity uses the same monster table as the game's loot code.
    static const char *qa = getenv("D3_CAMPAIGN_QA");
    if (qa && *qa)
    {
        const auto *victim = ACDTryToGet(idACDVictim);
        const auto *player = PlayerGetFirstInGame();
        if (victim && victim->IsMonster() && player && !PlayerGetNextInGame(player) &&
            !GameIsOpenWorld() && victim->GetMonsterSNO() != SNO_NONE &&
            (victim->GetMonsterSNO() == GlobalSNOGet(GLOBALSNO_MONSTER_SKELETON_KING) ||
             victim->GetMonsterSNO() == GlobalSNOGet(GLOBALSNO_MONSTER_BUTCHER)))
        {
            const bool butcher = victim->GetMonsterSNO() == GlobalSNOGet(GLOBALSNO_MONSTER_BUTCHER);
            fprintf(stderr, "campaign-qa: %s killed, monster=%d victim=%u killer=%u hero=%u\n",
                    butcher ? "Butcher" : "Skeleton King", (int)victim->GetMonsterSNO(),
                    (unsigned)idACDVictim, (unsigned)idACDKiller, (unsigned)player->idPlayerACD);
            const std::string path = std::string(qa) + (butcher ? "/butcher" : "/kill");
            if (FILE *out = fopen((path + ".tmp").c_str(), "w"))
            {
                fprintf(out, "%d %u %u %u\n", (int)victim->GetMonsterSNO(),
                        (unsigned)idACDVictim, (unsigned)idACDKiller, (unsigned)player->idPlayerACD);
                if (!fclose(out)) rename((path + ".tmp").c_str(), path.c_str());
            }
        }
    }
#endif
    if (gScripts.empty() || !gInGame)
    {
        return;
    }
    ActorCommonData * pt = ACDTryToGet(idACDVictim);
    if (!pt || !pt->IsMonster() || !pt->IsMonsterTeam() || gKills.size() >= 1000)
    {
        return;
    }
    const WorldPlace tPlace = pt->GetPlace();
    const CRefString sName = SNOToString(ACTOR_SNO, pt->GetActorSNO());
    gKills.push_back({idACDVictim, idACDKiller, sName.str(), (int)pt->eMonsterRarity, pt->AttributesGetInt(FastAttribKey(ATTRIBUTE_LEVEL)),
                      tPlace.wp.x, tPlace.wp.y, tPlace.wp.z});
}

// Each server update (D3ModCheatsUpdate, src/mods/cheats.cpp).
void D3ModScriptsUpdate()
{
    static unsigned s_nUpdates;
    static unsigned s_nGeneration = ~0u;
    const bool bSettingsChanged = d3_mod_generation() != s_nGeneration;
    s_nGeneration = d3_mod_generation();
    if (s_nUpdates++ % kScanEvery == 0 || bSettingsChanged)
    {
        Scan();
    }
    const bool bHeroes = PlayerGetFirstInGame() != NULL;
    const auto tNow = std::chrono::steady_clock::now();
    if (bHeroes && !gInGame)
    {
        gInGame = true;
        gtGameStart = gtLastUpdate = gtLastSecond = tNow;
        gHeroes.clear();
        gKills.clear();
        Each("OnGameStart");
    }
    else if (!bHeroes && gInGame)
    {
        gInGame = false;
        gHeroes.clear();
        gKills.clear();
        Each("OnGameEnd");
    }
#ifdef D3_SCRIPT_HUD
    // Never share a Lua state with the renderer or publish a partial layout.
    std::vector<ScriptHUD::Panel> panels;
    if (gInGame && PlayerGetNumPlayers() == 1)
    {
        for (Script * script : gScripts)
        {
            if (!script->L || !PushEvent(*script, "OnHUDUpdate")) continue;
            ScriptHUD::Panel panel;
            panel.name = script->sName;
            gPanel = &panel;
            bool ok = Call(*script, 0, "OnHUDUpdate");
            gPanel = NULL;
            if (!ok) WriteStatus();
            else if ((panel.actionBar || !panel.widgets.empty()) && panels.size() < 16)
                panels.push_back(std::move(panel));
        }
    }
    ScriptHUD::Layout(std::move(panels));
#endif
    if (!gInGame)
    {
        return;
    }
    WatchHeroes();
    std::vector<Kill> kills;
    kills.swap(gKills);
    for (const Kill & t : kills)
    {
        Each("OnKill", PushKill, &t, 2);
    }
    const double flSeconds = std::chrono::duration<double>(tNow - gtLastUpdate).count();
    gtLastUpdate = tNow;
    Each("OnUpdate", PushNumber, &flSeconds, 1);
    if (tNow - gtLastSecond >= std::chrono::seconds(1))
    {
        gtLastSecond += std::chrono::seconds(1);
        if (tNow - gtLastSecond > std::chrono::seconds(1))
        {
            gtLastSecond = tNow;  // after a long stall, one call, not a burst
        }
        Each("OnSecond");
    }
}

// The F10 overlay's Scripts page (src/host/overlay_menu.cpp). Any thread.
std::string D3ModScriptsFolder()
{
    return Folder();
}

void D3ModScriptsList(std::vector<D3ModScripts::Listed> & listed)
{
    MakeFolder();
    const std::string sFolder = Folder();
    std::vector<D3ModScripts::Listed> running;
    {
        std::lock_guard<std::mutex> lock(gListedLock);
        running = gListed;
    }
    listed.clear();
    for (const auto & sName : D3ScriptCatalog::Names(sFolder))
    {
        const auto it = std::find_if(running.begin(), running.end(),
            [&](const D3ModScripts::Listed & t) { return t.sName == sName; });
        listed.push_back({sName, D3ScriptCatalog::ReadDescription(sFolder + "/" + sName),
                          it == running.end() ? "" : it->sError, it != running.end() && it->bRunning});
    }
}
