// Polymorph hero, prototype (setting polymorph; issue #299). Off by default.
//
// A hero keeps its own class (items, loot, conversations and saves still see the class it was
// made as), but whenever it uses a skill that belongs to another class it takes that class's
// body (same gender) for as long as it fights with it, so the skill plays the animations it was
// made for. It goes back to its own body when it uses one of its own class's skills, or after
// a moment with no skill running.
//
// The swap is the game's own: ActorCommonData::ChangeActor, which Mirror Image uses on its
// clones. It changes the actor on the server (so the server times the skill with the new
// body's animations) and sends SMSG_CHANGE_ACTOR, on which every client rebuilds the hero's
// model with its worn items (ClientMessageReceive.cpp). The class a skill belongs to is the
// class whose skill kit (HeroData::arSkillKit) lists it; a skill several classes list (the
// shared utility kit) never swaps.
//
// A client normally plays a skill's animation before the server answers (preplay). It can't
// for a skill that swaps the body, since the body changes on the server, so the patched
// CPlayerInput.cpp asks D3ModPolymorphSwaps and lets the server play it.
//
// polymorph = noswap gives the test skills but never changes the body, to see how foreign
// skills play on the hero's own body.
//
// For testing, polymorph_skills (a comma-separated list of power names, such as
// "Wizard_Meteor,Monk_WaveOfLight") puts those skills on the hero's last skill slots when the
// setting changes or the hero enters a game. Prototype only: no skill picker, costs are paid in
// the hero's own resource, and a foreign skill's passive parts are not applied.
#include "X/Common/ActorCommonData.h"
#include "X/Common/Attributes/FastAttribConstantsSwig.h"
#include "X/Common/Definitions/GameBalanceDefinition.h"
#include "X/Common/Definitions/HeroDefinition.h"
#include "X/Common/Definitions/SkillKitDefinition.h"
#include "X/Common/Player.h"
#include "X/Common/SNO/SNOFiles.h"
#include "X/Server/Actors/ActorPowers.h"

#include <stdio.h>
#include <string.h>

#include <chrono>
#include <map>
#include <mutex>
#include <string>

void SPlayerSwitchActiveSkills(Player & tPlayer, const SNO snoPower, const RuneType eRuneType, const int32 nSlot,
                               const BOOL bApplyCooldown);  // X/Server/SPlayer.cpp

namespace {

const int kClasses = 7;          // PLAYER_CLASS_DEMONHUNTER .. PLAYER_CLASS_NECROMANCER
const int kShared = -2;          // a skill more than one class lists
const int kBackAfterMs = 1500;   // back to the hero's own body after this long with no skill

struct Bodies
{
    SNO arMale[kClasses];
    SNO arFemale[kClasses];
    std::map<SNO, int> mapPowerClass;
};

std::once_flag s_tOnce;
Bodies s_tBodies;

void sBuild()
{
    for (int c = 0; c < kClasses; c++)
    {
        s_tBodies.arMale[c] = SNO_NONE;
        s_tBodies.arFemale[c] = SNO_NONE;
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
        s_tBodies.arMale[c] = ptHero->snoActorMale;
        s_tBodies.arFemale[c] = ptHero->snoActorFemale;
        SNO arKits[4];
        for (int k = 0; k < 4; k++)
            arKits[k] = ptHero->arSkillKit[k];
        GBUnlockR(pdefGB);

        for (int k = 0; k < 4; k++)
        {
            if (arKits[k] == SNO_NONE || arKits[k] == INVALID_SNO)
                continue;
            ScopedSkillKitDefinitionLockR pdefKit(arKits[k]);
            if (!pdefKit)
                continue;
            const int32 nCount = pdefKit->serActiveSkillEntries.dwSize / sizeof(ActiveSkillEntry);
            for (int32 i = 0; i < nCount; i++)
            {
                const SNO snoPower = pdefKit->arActiveSkillEntries[i].snoPower;
                if (snoPower == SNO_NONE || snoPower == INVALID_SNO)
                    continue;
                std::map<SNO, int>::iterator it = s_tBodies.mapPowerClass.find(snoPower);
                if (it == s_tBodies.mapPowerClass.end())
                    s_tBodies.mapPowerClass[snoPower] = c;
                else if (it->second != c)
                    it->second = kShared;
            }
        }
    }
    int nPerClass[kClasses] = {0};
    for (std::map<SNO, int>::iterator it = s_tBodies.mapPowerClass.begin(); it != s_tBodies.mapPowerClass.end(); ++it)
        if (it->second >= 0)
            nPerClass[it->second]++;
    fprintf(stderr, "polymorph: class skills DH %d Barb %d Wiz %d WD %d Monk %d Crus %d Necro %d\n", nPerClass[0], nPerClass[1],
           nPerClass[2], nPerClass[3], nPerClass[4], nPerClass[5], nPerClass[6]);
}

const Bodies & sBodies()
{
    std::call_once(s_tOnce, sBuild);
    return s_tBodies;
}

bool sOn()
{
    return d3_mod_on("polymorph") != 0;
}

// "noswap": the test skills are given but the body never changes, so a foreign skill plays on
// the hero's own body with whatever animation that body has for it.
bool sSwap()
{
    return sOn() && strcmp(d3_mod_str("polymorph"), "noswap") != 0;
}

int sPowerClass(SNO snoPower)
{
    const Bodies & t = sBodies();
    std::map<SNO, int>::const_iterator it = t.mapPowerClass.find(snoPower);
    return it == t.mapPowerClass.end() ? -1 : it->second;
}

// The class and gender of a hero body, or false for any other actor.
bool sBodyOf(SNO snoActor, int & nClass, bool & bFemale)
{
    const Bodies & t = sBodies();
    for (int c = 0; c < kClasses; c++)
    {
        if (snoActor != SNO_NONE && snoActor == t.arMale[c])
        {
            nClass = c;
            bFemale = false;
            return true;
        }
        if (snoActor != SNO_NONE && snoActor == t.arFemale[c])
        {
            nClass = c;
            bFemale = true;
            return true;
        }
    }
    return false;
}

SNO sBodyFor(int nClass, bool bFemale)
{
    const Bodies & t = sBodies();
    if (nClass < 0 || nClass >= kClasses)
        return SNO_NONE;
    return bFemale ? t.arFemale[nClass] : t.arMale[nClass];
}

// The body a skill wants on a body, or SNO_NONE for no change.
SNO sWanted(SNO snoBody, SNO snoPower)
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

uint64_t sNowMs()
{
    return (uint64_t)std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

std::map<ACDID, uint64_t> s_mapLastSkill;  // server thread only
std::map<ACDID, unsigned> s_mapSkillsGiven;

void sChange(ActorCommonData & tACD, SNO snoBody, const char * szWhy)
{
    fprintf(stderr, "polymorph: hero %d body %d -> %d (%s)\n", (int)tACD.id, (int)tACD.GetActorSNO(), (int)snoBody, szWhy);
    tACD.ChangeActor(snoBody);
}

// The hero's own body: its class, in the gender its current body has.
SNO sHomeBody(const ActorCommonData & tACD)
{
    int nBodyClass;
    bool bFemale;
    if (!sBodyOf(tACD.GetActorSNO(), nBodyClass, bFemale))
        return SNO_NONE;
    return sBodyFor((int)PlayerGetPlayerClass(&tACD), bFemale);
}

void sGiveTestSkills(Player & tPlayer)
{
    const char * szList = d3_mod_str("polymorph_skills");
    if (!szList || !*szList || !strcmp(szList, "-"))
        return;
    std::string sList(szList);
    int nSlot = NUM_SKILL_SLOTS - 1;
    size_t nStart = 0;
    while (nStart <= sList.size() && nSlot >= 1)
    {
        size_t nEnd = sList.find(',', nStart);
        if (nEnd == std::string::npos)
            nEnd = sList.size();
        std::string sName = sList.substr(nStart, nEnd - nStart);
        while (!sName.empty() && sName[0] == ' ')
            sName.erase(0, 1);
        while (!sName.empty() && sName[sName.size() - 1] == ' ')
            sName.erase(sName.size() - 1);
        nStart = nEnd + 1;
        if (sName.empty())
            continue;
        const SNO snoPower = SNOFileLookupGUID(POWER_SNO, sName.c_str());
        if (snoPower == SNO_NONE || snoPower == INVALID_SNO)
        {
            fprintf(stderr, "polymorph: no power named %s\n", sName.c_str());
            continue;
        }
        fprintf(stderr, "polymorph: slot %d = %s (%d, class %d)\n", nSlot, sName.c_str(), (int)snoPower, sPowerClass(snoPower));
        SPlayerSwitchActiveSkills(tPlayer, snoPower, RUNE_TYPE_INVALID, nSlot, FALSE);
        nSlot--;
    }
}

}  // namespace

// Client (CPlayerInput.cpp): whether using this skill on this body changes the body, so the
// client must let the server play its animation.
int D3ModPolymorphSwaps(int snoBody, int snoPower)
{
    if (!sSwap())
        return 0;
    return sWanted((SNO)snoBody, (SNO)snoPower) != SNO_NONE;
}

// Server (Powers.cpp, PowerStartEx): a skill passed its checks and is about to start.
void D3ModPolymorphBeforePower(ActorCommonData & tACD, int snoPower)
{
    if (!sSwap() || !ACDIsPlayer(tACD.id))
        return;
    if (sPowerClass((SNO)snoPower) < 0)
        return;
    s_mapLastSkill[tACD.id] = sNowMs();
    const SNO snoBody = sWanted(tACD.GetActorSNO(), (SNO)snoPower);
    if (snoBody != SNO_NONE)
        sChange(tACD, snoBody, "skill");
}

// Server, once per update (src/mods/cheats.cpp).
void D3ModPolymorphUpdate()
{
    const bool bOn = sOn();
    const bool bSwap = sSwap();
    static bool s_bWasOn;
    if (!bOn && !s_bWasOn)
        return;
    s_bWasOn = bOn;
    const unsigned nGeneration = d3_mod_generation() + 1;
    const uint64_t uNow = sNowMs();
    for (Player * ptPlayer = PlayerGetFirstInGame(); ptPlayer; ptPlayer = PlayerGetNextInGame(ptPlayer))
    {
        ActorCommonData * ptACD = ACDTryToGet(ptPlayer->idPlayerACD);
        if (!ptACD || !ptACD->IsInWorld())
            continue;
        if (bOn && s_mapSkillsGiven[ptACD->id] != nGeneration)
        {
            s_mapSkillsGiven[ptACD->id] = nGeneration;
            sGiveTestSkills(*ptPlayer);
        }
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
        sChange(*ptACD, snoHome, bSwap ? "idle" : "swap off");
    }
}
