// Classless hero (setting classless; issue #299). Experimental, off by default (Mods: Experimental).
//
// A hero keeps its own class (items, loot, conversations, paragon and saves still see the class
// it was made as) but can put any class's active skills on its skill bar. The skill plays on the
// hero's own body with the nearest animation that body has (sometimes none), which our tests
// showed is stable for every kind of skill: casts, channels, movement, melee.
//
// How the game is taught:
// - A hero's skills come from its class's skill kit (HeroData::arSkillKit). The game asks the kit
//   for a skill's entry (unlock level, rune levels, category) through
//   SkillKitGetMatchingActiveSkillEntry. With the setting on, a skill the hero's kit lacks is
//   looked up in the other classes' kits (D3ModClasslessActiveEntry), so training it, its rune
//   levels and the check when a hero loads all work. With it off the game's load check drops
//   other classes' skills from the bar, as it does any skill the kit lacks.
// - The console skill menu shows one class's six categories. Classless forces its "elective"
//   paging (left/right past the last category) and lets that paging go on through the other
//   classes: after the hero's sixth category comes the next class's first, and so on round all
//   seven (D3ModClasslessStepClass). The header names the class. Selecting a ring slot opens the
//   class of the skill in it.
// - A skill costs the hero's own resource. Other classes' costs are scaled by the size of the two
//   classes' pools (a 40 Arcane Power Meteor costs 40 Fury; a 150 Mana Zombie Charger about 20
//   Fury) through the game's own per-skill cost override, so the hero's resource pays and the
//   "Not enough" checks agree (D3ModClasslessUpdate). Skills that generate another class's
//   resource don't fill the hero's.
// - Passives stay the hero's own class's for now.
//
// classless = swap (not in the menu; prototype) also gives the hero the skill's class's body
// while it uses the skill (ActorCommonData::ChangeActor, as Mirror Image's clones use), so the
// skill plays its own animations, and gives its own body back after a moment with no skill. The
// client lets the server play a skill that swaps the body instead of playing it first.
#include "X/Common/ActorCommonData.h"
#include "X/Common/Attributes/FastAttribConstantsSwig.h"
#include "X/Common/Definitions/GameBalanceDefinition.h"
#include "X/Common/Definitions/HeroDefinition.h"
#include "X/Common/Definitions/PowerDefinition.h"
#include "X/Common/Definitions/SkillKitDefinition.h"
#include "X/Common/Player.h"
#include "X/Common/Powers/PowersCommon.h"
#include "X/Common/SNO/SNOFiles.h"
#include "X/Common/TagMaps/PowerTags.h"
#include "X/Server/Actors/ActorPowers.h"

#include <float.h>
#include <stdio.h>
#include <string.h>

#include <chrono>
#include <map>
#include <mutex>
#include <set>

namespace {

const int kClasses = 7;          // PLAYER_CLASS_DEMONHUNTER .. PLAYER_CLASS_NECROMANCER
const int kShared = -2;          // a skill more than one class lists
const int kBackAfterMs = 1500;   // swap: back to the hero's own body after this long with no skill
const float kMaxCostShare = 0.75f;  // a scaled cost never takes more than this of the hero's pool

struct Classes
{
    SNO arMale[kClasses];
    SNO arFemale[kClasses];
    SNO arKit[kClasses];                // each class's own kit (arSkillKit[0])
    std::set<SNO> setKits;              // every kit a hero class lists
    float arPrimaryBase[kClasses];
    float arSecondaryBase[kClasses];
    std::map<SNO, int> mapPowerClass;   // class, or kShared
    std::map<SNO, const ActiveSkillEntry *> mapEntry;
};

std::once_flag s_tOnce;
Classes s_tClasses;

void sBuild()
{
    Classes & t = s_tClasses;
    for (int c = 0; c < kClasses; c++)
    {
        t.arMale[c] = t.arFemale[c] = t.arKit[c] = SNO_NONE;
        t.arPrimaryBase[c] = t.arSecondaryBase[c] = 0.0f;
        const GBID gbid = PlayerClassToGBID((PlayerClass)c);
        if (gbid == GBID_NONE)
            continue;
        const GameBalanceDefinition * pdefGB = NULL;
        const HeroData * ptHero = (const HeroData *)GBLockR(GBHandle(GB_HEROS, gbid), pdefGB, TRUE);
        if (!ptHero)
        {
            if (pdefGB)
                GBUnlockR(pdefGB);
            continue;
        }
        t.arMale[c] = ptHero->snoActorMale;
        t.arFemale[c] = ptHero->snoActorFemale;
        t.arKit[c] = ptHero->arSkillKit[0];
        t.arPrimaryBase[c] = ptHero->flAttributesPrimaryResourceBase;
        t.arSecondaryBase[c] = ptHero->flAttributesSecondaryResourceBase;
        SNO arKits[4];
        for (int k = 0; k < 4; k++)
            arKits[k] = ptHero->arSkillKit[k];
        GBUnlockR(pdefGB);

        for (int k = 0; k < 4; k++)
        {
            if (arKits[k] == SNO_NONE || arKits[k] == INVALID_SNO)
                continue;
            t.setKits.insert(arKits[k]);
            ScopedSkillKitDefinitionLockR pdefKit(arKits[k]);
            if (!pdefKit)
                continue;
            const int32 nCount = pdefKit->serActiveSkillEntries.dwSize / sizeof(ActiveSkillEntry);
            for (int32 i = 0; i < nCount; i++)
            {
                const ActiveSkillEntry * ptEntry = &pdefKit->arActiveSkillEntries[i];
                const SNO snoPower = ptEntry->snoPower;
                if (snoPower == SNO_NONE || snoPower == INVALID_SNO)
                    continue;
                std::map<SNO, int>::iterator it = t.mapPowerClass.find(snoPower);
                if (it == t.mapPowerClass.end())
                {
                    t.mapPowerClass[snoPower] = c;
                    t.mapEntry[snoPower] = ptEntry;
                }
                else if (it->second != c)
                {
                    it->second = kShared;
                }
            }
        }
    }
    int nPerClass[kClasses] = {0};
    for (std::map<SNO, int>::iterator it = t.mapPowerClass.begin(); it != t.mapPowerClass.end(); ++it)
        if (it->second >= 0)
            nPerClass[it->second]++;
    fprintf(stderr, "classless: class skills DH %d Barb %d Wiz %d WD %d Monk %d Crus %d Necro %d\n", nPerClass[0],
            nPerClass[1], nPerClass[2], nPerClass[3], nPerClass[4], nPerClass[5], nPerClass[6]);
}

const Classes & sClasses()
{
    std::call_once(s_tOnce, sBuild);
    return s_tClasses;
}

bool sOn()
{
    return d3_mod_on("classless") != 0;
}

bool sSwap()
{
    return sOn() && strcmp(d3_mod_str("classless"), "swap") == 0;
}

int sPowerClass(SNO snoPower)
{
    const Classes & t = sClasses();
    std::map<SNO, int>::const_iterator it = t.mapPowerClass.find(snoPower);
    return it == t.mapPowerClass.end() ? -1 : it->second;
}

// ---- the body swap (classless = swap) ----

bool sBodyOf(SNO snoActor, int & nClass, bool & bFemale)
{
    const Classes & t = sClasses();
    for (int c = 0; c < kClasses && snoActor != SNO_NONE; c++)
    {
        if (snoActor == t.arMale[c] || snoActor == t.arFemale[c])
        {
            nClass = c;
            bFemale = snoActor == t.arFemale[c];
            return true;
        }
    }
    return false;
}

SNO sBodyFor(int nClass, bool bFemale)
{
    if (nClass < 0 || nClass >= kClasses)
        return SNO_NONE;
    const Classes & t = sClasses();
    return bFemale ? t.arFemale[nClass] : t.arMale[nClass];
}

SNO sWantedBody(SNO snoBody, SNO snoPower)
{
    const int nPowerClass = sPowerClass(snoPower);
    if (nPowerClass < 0)
        return SNO_NONE;
    int nBodyClass;
    bool bFemale;
    if (!sBodyOf(snoBody, nBodyClass, bFemale) || nBodyClass == nPowerClass)
        return SNO_NONE;
    return sBodyFor(nPowerClass, bFemale);
}

SNO sHomeBody(const ActorCommonData & tACD)
{
    int nBodyClass;
    bool bFemale;
    if (!sBodyOf(tACD.GetActorSNO(), nBodyClass, bFemale))
        return SNO_NONE;
    return sBodyFor((int)PlayerGetPlayerClass(&tACD), bFemale);
}

uint64_t sNowMs()
{
    return (uint64_t)std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

std::map<ACDID, uint64_t> s_mapLastSkill;           // server thread only
std::map<ACDID, std::set<SNO> > s_mapCostOverrides;  // server thread only

void sChangeBody(ActorCommonData & tACD, SNO snoBody, const char * szWhy)
{
    fprintf(stderr, "classless: hero %d body %d -> %d (%s)\n", (int)tACD.id, (int)tACD.GetActorSNO(), (int)snoBody, szWhy);
    tACD.ChangeActor(snoBody);
}

// ---- costs ----

FastAttribKey sCostKey(SNO snoPower)
{
    return MakeAttribKey(ATTRIBUTE_POWER_PRIMARY_RESOURCE_COST_OVERRIDE, snoPower);
}

// Another class's skill's cost in the hero's own primary resource.
float sScaledCost(const ActorCommonData & tACD, SNO snoPower, int nOwner, int nHero)
{
    const Classes & t = sClasses();
    AutoPowerDefinitionR pdefPower(snoPower);
    float flCost = PowerGetFormulaValue(&tACD, pdefPower, TAG_POWER_COST_RESOURCE, -1, -1, 0);
    if (PowerIsChannelled(tACD, pdefPower))
        flCost = PowerGetFormulaValue(&tACD, pdefPower, TAG_POWER_COST_CONTINUAL_RESOURCE, -1, -1, 0);
    if (!(flCost > 0.000001f))
        return 0.0f;
    const float flOwnerPool = pdefPower->bUseSecondaryResource ? t.arSecondaryBase[nOwner] : t.arPrimaryBase[nOwner];
    const float flHeroPool = t.arPrimaryBase[nHero];
    if (!(flOwnerPool > 0.0f) || !(flHeroPool > 0.0f))
        return flCost;
    float flScaled = flCost * flHeroPool / flOwnerPool;
    if (flScaled > flHeroPool * kMaxCostShare)
        flScaled = flHeroPool * kMaxCostShare;
    if (flScaled < 1.0f)
        flScaled = 1.0f;
    return flScaled;
}

void sUpdateCosts(Player & tPlayer, ActorCommonData & tACD, bool bOn)
{
    std::set<SNO> & setSet = s_mapCostOverrides[tACD.id];
    std::set<SNO> setWanted;
    const int nHero = (int)PlayerGetPlayerClass(&tACD);
    if (bOn && nHero >= 0 && nHero < kClasses)
    {
        for (int i = 0; i < NUM_SKILL_SLOTS; i++)
        {
            const SNO snoPower = tPlayer.tHeroStateData.tSavedData.tActiveSkills[i].snoSkill;
            if (snoPower == SNO_NONE || snoPower == INVALID_SNO)
                continue;
            const int nOwner = sPowerClass(snoPower);
            if (nOwner < 0 || nOwner == nHero)
                continue;
            const float flCost = sScaledCost(tACD, snoPower, nOwner, nHero);
            if (!(flCost > 0.0f))
                continue;
            setWanted.insert(snoPower);
            if (tACD.AttributesGetFloat(sCostKey(snoPower)) != flCost)
            {
                tACD.AttributesSetFloat(sCostKey(snoPower), flCost);
                fprintf(stderr, "classless: hero %d skill %d costs %.1f\n", (int)tACD.id, (int)snoPower, flCost);
            }
        }
    }
    for (std::set<SNO>::iterator it = setSet.begin(); it != setSet.end(); ++it)
        if (!setWanted.count(*it))
            tACD.AttributesSetFloat(sCostKey(*it), FLT_MAX);
    setSet.swap(setWanted);
}

// ---- the skill menu ----

int s_nViewClass = -1;  // the class the skill menu shows, -1 for the hero's own (client)

}  // namespace

int D3ModClasslessOn()
{
    return sOn() ? 1 : 0;
}

// The class whose skill kit lists a skill, or -1 (none, or more than one class).
int D3ModClasslessPowerClass(int snoPower)
{
    if (!sOn())
        return -1;
    const int nClass = sPowerClass((SNO)snoPower);
    return nClass >= 0 ? nClass : -1;
}

// SkillKitGetMatchingActiveSkillEntry found no entry for a skill in a kit: with the setting on and
// a hero class's kit, another class's entry for it.
const ActiveSkillEntry * D3ModClasslessActiveEntry(SNO snoSkillKit, SNO snoPower)
{
    if (!sOn())
        return NULL;
    const Classes & t = sClasses();
    if (!t.setKits.count(snoSkillKit))
        return NULL;
    std::map<SNO, const ActiveSkillEntry *>::const_iterator it = t.mapEntry.find(snoPower);
    return it == t.mapEntry.end() ? NULL : it->second;
}

// A class's own skill kit, for the skill menu.
int D3ModClasslessClassKit(int nClass)
{
    if (nClass < 0 || nClass >= kClasses)
        return SNO_NONE;
    return (int)sClasses().arKit[nClass];
}

// The class the skill menu shows for a hero of nHeroClass.
int D3ModClasslessViewClass(int nHeroClass)
{
    if (!sOn() || s_nViewClass < 0 || s_nViewClass >= kClasses)
        return nHeroClass;
    return s_nViewClass;
}

// The menu pages past a class's last (nStep 1) or first (-1) category: shows the next or the
// previous class. Returns 1 when it did, so the menu reads its lists again.
int D3ModClasslessStepClass(int nHeroClass, int nStep)
{
    if (!sOn() || nHeroClass < 0 || nHeroClass >= kClasses)
        return 0;
    const int nNow = D3ModClasslessViewClass(nHeroClass);
    // The hero's class comes first, then the others in the game's order.
    int nOrder = (nNow - nHeroClass + kClasses) % kClasses;
    nOrder = (nOrder + nStep + kClasses) % kClasses;
    s_nViewClass = (nHeroClass + nOrder) % kClasses;
    return 1;
}

// A ring slot was selected: show the class of the skill in it (the hero's own when empty).
void D3ModClasslessViewPower(int snoPower, int nHeroClass)
{
    const int nClass = D3ModClasslessPowerClass(snoPower);
    s_nViewClass = nClass >= 0 ? nClass : nHeroClass;
}

// Client (CPlayerInput.cpp): whether using this skill on this body changes the body (swap), so
// the client must let the server play its animation.
int D3ModClasslessSwaps(int snoBody, int snoPower)
{
    if (!sSwap())
        return 0;
    return sWantedBody((SNO)snoBody, (SNO)snoPower) != SNO_NONE;
}

// Server (Powers.cpp, PowerStartEx): a skill passed its checks and is about to start.
void D3ModClasslessBeforePower(ActorCommonData & tACD, int snoPower)
{
    if (!sSwap() || !ACDIsPlayer(tACD.id))
        return;
    if (sPowerClass((SNO)snoPower) < 0)
        return;
    s_mapLastSkill[tACD.id] = sNowMs();
    const SNO snoBody = sWantedBody(tACD.GetActorSNO(), (SNO)snoPower);
    if (snoBody != SNO_NONE)
        sChangeBody(tACD, snoBody, "skill");
}

// Server, once per update (src/mods/cheats.cpp).
void D3ModClasslessUpdate()
{
    static unsigned s_nUpdates;
    const bool bOn = sOn();
    const bool bSwap = sSwap();
    static bool s_bWasOn;
    if (!bOn && !s_bWasOn)
        return;
    const bool bCosts = (++s_nUpdates % 30) == 0 || bOn != s_bWasOn;
    s_bWasOn = bOn;
    const uint64_t uNow = sNowMs();
    for (Player * ptPlayer = PlayerGetFirstInGame(); ptPlayer; ptPlayer = PlayerGetNextInGame(ptPlayer))
    {
        ActorCommonData * ptACD = ACDTryToGet(ptPlayer->idPlayerACD);
        if (!ptACD || !ptACD->IsInWorld())
            continue;
        if (bCosts)
            sUpdateCosts(*ptPlayer, *ptACD, bOn);
        const SNO snoHome = sHomeBody(*ptACD);
        if (snoHome == SNO_NONE || ptACD->GetActorSNO() == snoHome)
            continue;
        if (bSwap)
        {
            if (ActorPowersGetPrimary((ActorID)ACDGetOwner(ptACD->id)) != POWERID_INVALID)
            {
                s_mapLastSkill[ptACD->id] = uNow;
                continue;
            }
            if (uNow - s_mapLastSkill[ptACD->id] < (uint64_t)kBackAfterMs)
                continue;
        }
        sChangeBody(*ptACD, snoHome, bSwap ? "idle" : "swap off");
    }
}
