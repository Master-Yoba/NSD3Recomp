// Gear and skills for the offline campaign test. The numbers are the ones the game's own
// item comparison shows, and a change goes to the server as the same request the console
// menus send, so the server still checks level, slot and cooldown. Nothing is created.
#include "X/Common/Definitions/HeroDefinition.h"
#include "X/Common/Definitions/SkillKitDefinition.h"
#include "X/Common/Items.h"
#include "X/Common/Networking/GameMessage.h"
#include "X/Client/UserInterface/Console/UIConsoleInventoryView.h"

namespace UIInventory {
BOOL GetComparisonValues(ActorCommonData *, ACDID, const BOOL, const BOOL, float &, float &, float &);
void QuickMoveToEmptySlot(const ActorCommonData &, ActorCommonData &, int32 &, InventorySlotType *, BOOL, Player *);
namespace Console { BOOL ItemCanBeWornByThisPlayer(const ActorCommonData &, const ActorCommonData &); }
}
namespace UIUtils { namespace Console { void SetJunkFlag(ActorCommonData &, BOOL, Player *); } }
void CACDInventoryRequestUse(ActorCommonData &, ACDID, BOOL, Player *);
void MessageSendToServer(GameMessageType, void *, uint32, const Player *);
void ACDInventoryWhereCanThisGo(const ActorCommonData &, const GBID, int32 &, InventorySlotType *);
int32 PlayerGetNumAvailableSkillSlots(const ActorCommonData &);
BOOL PowerIsCoolDownDone(const ActorCommonData &, SNO);
uint32 CGameGetPredictedServerTime();
namespace Controller { InputButton GetButtonFromSlot(int32, const Player *); }

namespace Console { namespace Screens { BOOL IsScreenSetOpen(); void CloseScreenSet(BOOL, BOOL); } }

namespace CampaignGear {

// Damage, toughness and recovery change as fractions of the hero's present values.
static void List(FILE *f, ActorCommonData *hero, int64_t tick)
{
    static int64_t next;
    static int count = -1;
    static std::string text;
    const int filled = ACDInventoryGetNumFilledSlots(*hero, SLOT_PLAYER_BACKPACK);
    if (tick >= next || filled != count)
    {
        next = tick + 1500;
        count = filled;
        text.clear();
        ACDIterator it;
        while (ActorCommonDataIterate(it))
        {
            auto *a = it.ptElement;
            if (!a || !a->IsItem() || a->IsInWorld() || a->GetInventoryLocation().idACDContainer != hero->id || a->GetInventoryLocation().eSlot != SLOT_PLAYER_BACKPACK) continue;
            float tough = 0, damage = 0, heal = 0;
            int32 slots = 0;
            InventorySlotType where[4] = {-1, -1, -1, -1};
            const bool unknown = ItemIsUnidentified(*a);
            bool wear = ItemIsEquippable(*a);
            if (wear) ACDInventoryWhereCanThisGo(*hero, a->hGB.gbid, slots, where);
            wear = wear && where[0] != -1 && UIInventory::Console::ItemCanBeWornByThisPlayer(*hero, *a)
                && ItemOwnerMeetsRequirements(*a, *hero, nullptr);
            if (wear && !unknown) UIInventory::GetComparisonValues(hero, a->id, FALSE, FALSE, tough, damage, heal);
            char line[256];
            snprintf(line, sizeof line, "B %u %d %d %d %d %.3f %.3f %.3f %s\n", (unsigned)a->id, (int)where[0], (int)wear, (int)unknown,
                     a->AttributesGetInt(FastAttribKey(ATTRIBUTE_ITEM_FLAGGED_AS_JUNK)) ? 2 : (int)ItemCanBeMarkedAsJunk(*a),
                     damage, tough, heal, SNOToString(ACTOR_SNO, a->GetActorSNO()).str());
            text += line;
        }
    }
    fputs(text.c_str(), f);
}

// The skills on the buttons, whether each is off its cooldown, and the hero's fury.
static void Skills(FILE *f, Player *player, ActorCommonData *hero, const int *buttons)
{
    const int slots = PlayerGetNumAvailableSkillSlots(*hero);
    for (int i = 0; i < slots && i < 6; ++i)
    {
        const auto &s = player->tHeroStateData.tSavedData.tActiveSkills[i];
        if (s.snoSkill == SNO_NONE) continue;
        const uint32 ends = hero->AttributesGetInt(MakeAttribKey(ATTRIBUTE_POWER_COOLDOWN, s.snoSkill));
        const unsigned b = (unsigned)Controller::GetButtonFromSlot(i, player);
        fprintf(f, "K %d %d %d %d %s\n", i, b < 16 ? buttons[b] : -1, (int)(ends == (uint32)-1 || CGameGetPredictedServerTime() >= ends),
                (int)s.eRuneType, SNOToString(POWER_SNO, s.snoSkill).str());
    }
    fprintf(f, "F %.0f %d\n", hero->AttributesGetFloat(MakeAttribKey(ATTRIBUTE_RESOURCE_CUR, RESOURCE_TYPE_FURY)), slots);
}

static int RuneLevel(const ActiveSkillEntry &e, int rune)
{
    const int32 need[] = {e.nRuneAReq, e.nRuneBReq, e.nRuneCReq, e.nRuneDReq, e.nRuneEReq};
    return need[rune];
}

// "skill 1 Barbarian_Rend Barbarian_HammerOfTheAncients": the first of these the hero has
// learned goes into that slot, with its first learned rune. "Barbarian_Rend@18@11" prefers
// the rune that comes at level 18, then the one at 11.
static void Skill(Player *player, ActorCommonData *hero, int slot, char *names)
{
    const int level = hero->AttributesGetInt(FastAttribKey(ATTRIBUTE_LEVEL));
    if (slot < 0 || slot >= PlayerGetNumAvailableSkillSlots(*hero)) return;
    const ActiveSkillEntry *e = nullptr;
    char *name = nullptr;
    SNO power = SNO_NONE;
    char *wanted = nullptr;
    for (name = strtok(names, " \n"); name; name = strtok(nullptr, " \n"))
    {
        wanted = strchr(name, '@');
        if (wanted) *wanted++ = 0;
        power = SNOFileLookupGUID(POWER_SNO, name);
        e = power == SNO_NONE ? nullptr : SkillKitGetMatchingActiveSkillEntry(hero->GetSkillKit(), power);
        if (e && e->nMasteryReq <= level) break;
    }
    if (!name) return;
    int rune = -1;
    for (int i = 0; i < 5; ++i)
        if (RuneLevel(*e, i) <= level && (rune < 0 || RuneLevel(*e, i) < RuneLevel(*e, rune))) rune = i;
    for (bool found = false; wanted && !found; wanted = strchr(wanted, '@') ? strchr(wanted, '@') + 1 : nullptr)
        for (int i = 0; i < 5; ++i)
            if (RuneLevel(*e, i) == atoi(wanted) && RuneLevel(*e, i) <= level) { rune = i; found = true; }
    const auto &now = player->tHeroStateData.tSavedData.tActiveSkills[slot];
    if (now.snoSkill == power && now.eRuneType == rune) return;
    AssignSkillMessage m;
    memset(&m, 0, sizeof m);
    m.snoPower = power;
    m.nRuneType = rune;
    m.nSlot = slot;
    fprintf(stderr, "campaign-qa: level %d, slot %d: %s needs %d, rune %d of levels %d %d %d %d %d\n", level, slot, name,
            e->nMasteryReq, rune, e->nRuneAReq, e->nRuneBReq, e->nRuneCReq, e->nRuneDReq, e->nRuneEReq);
    MessageSendToServer(CMSG_TRY_ASSIGN_SKILL_TO_SLOT, &m, sizeof m, player);
}

static void Passive(Player *player, ActorCommonData *hero, int slot, const char *name)
{
    const SNO power = SNOFileLookupGUID(POWER_SNO, name);
    if (power == SNO_NONE || slot < 0 || slot > 3) return;
    AssignTraitsMessage m;
    memset(&m, 0, sizeof m);
    for (int i = 0; i < 4; ++i)
    {
        m.snoPower[i] = player->tHeroStateData.tSavedData.snoTraits[i];
        if (m.snoPower[i] == power) return;
    }
    m.snoPower[slot] = power;
    fprintf(stderr, "campaign-qa: passive %d: %s\n", slot, name);
    MessageSendToServer(CMSG_TRY_ASSIGN_TRAITS, &m, sizeof m, player);
}

// New whole lines of the "act" file, once each.
static bool Requests(const std::string &base, Player *player, ActorCommonData *hero)
{
    static long offset = 0;
    FILE *f = fopen((base + "act").c_str(), "r");
    bool dump = false;
    if (!f) return dump;
    fseek(f, offset, SEEK_SET);
    char line[256], name[128];
    while (fgets(line, sizeof line, f) && strchr(line, '\n'))
    {
        offset = ftell(f);
        unsigned id = 0;
        int slot = 0;
        if (!strncmp(line, "floor", 5)) dump = true;
        if (!strncmp(line, "close", 5) && Console::Screens::IsScreenSetOpen()) Console::Screens::CloseScreenSet(TRUE, FALSE);
        if (!hero->IsAlive()) continue;
        if (sscanf(line, "skill %d %127[^\n]", &slot, name) == 2) { Skill(player, hero, slot, name); continue; }
        if (sscanf(line, "passive %d %127s", &slot, name) == 2) { Passive(player, hero, slot, name); continue; }
        if (sscanf(line, "%*s %u", &id) != 1) continue;
        auto *item = ACDTryToGet((ACDID)id);
        if (!item || !item->IsItem() || item->GetInventoryLocation().idACDContainer != hero->id || item->GetInventoryLocation().eSlot != SLOT_PLAYER_BACKPACK) continue;
        if (!strncmp(line, "junk ", 5) && ItemCanBeMarkedAsJunk(*item)) UIUtils::Console::SetJunkFlag(*item, TRUE, player);
        else if (!strncmp(line, "identify ", 9) && ItemIsUnidentified(*item)) UIInventory::Console::SendIdentifyRequest(player, item->id);  // the console's cast, as its inventory starts it
        else if (!strncmp(line, "equip ", 6) && !ItemIsUnidentified(*item) && ItemIsEquippable(*item) &&
                 UIInventory::Console::ItemCanBeWornByThisPlayer(*hero, *item) && ItemOwnerMeetsRequirements(*item, *hero, nullptr))
        {
            int32 slots = 0;
            InventorySlotType where[4];
            ACDInventoryWhereCanThisGo(*hero, item->hGB.gbid, slots, where);
            if (where[0] != -1) UIInventory::QuickMoveToEmptySlot(*hero, *item, slots, where, FALSE, player);
        }
    }
    fclose(f);
    return dump;
}

}  // namespace CampaignGear
