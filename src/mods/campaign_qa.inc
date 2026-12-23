// Client-only observer and expiring virtual controller for offline campaign QA.
#include "X/Client/Camera/CameraManager.h"
#include "X/Client/Console/Online.h"
#include "X/Common/Quests/Quests.h"
#include "X/Common/Definitions/ActDefinition.h"
#include "X/Common/ActorInventory.h"
#include "X/Common/Attributes/FastAttribute.h"
#include "X/Common/SNO/SNOFiles.h"
#include "X/Client/Movement/CActorMovement.h"
#include "X/Client/UserInterface/Interface/UIConversations.h"
#include "X/Common/Nav/NavCellPath.h"
#include "X/Common/Nav/NavZone.h"
#include "X/Common/GameCommonData.h"
#include "X/Common/World.h"
#include "X/Common/SceneCommon.h"
#include "X/Common/Definitions/SceneDefinition.h"
#include <chrono>
#include <string>
#include <vector>
#include "campaign_nav.inc"
#include "campaign_gear.inc"
#include "campaign_quests.inc"

extern "C" void d3_campaign_qa_pad(int, int, int, int);
extern "C" void d3_campaign_qa_dodge(int, int);  // the right stick, which the buttons file cannot push
extern "C" double d3_clock_speed(void);
extern "C" int64_t nnosGetSystemTick(void);  // the game's clock, which D3_CAMPAIGN_SPEED can quicken

namespace Controller { InputButton GetPotionButton(const Player *); }
namespace UIMultiplayerDeathMenu { namespace Console {
BOOL IsActiveForController(int32);
BOOL PlayerHasResTimer(int32);
} }

// Query only short legs on client terrain. The stick still has to walk them.
static bool CampaignLeg(Player *player, WorldPlace dest, float &dx, float &dy)
{
    auto *actor = RActorTryToGet(player->idPlayerRActor);
    if (!actor || !actor->ptCActorMovement) return false;
    auto origin = dest.wp;
    dest.wp.x += dx;
    dest.wp.y += dy;
    PathPoint2DList path;
    path.SetPool(NavCellPathGetPointPool());
    auto result = actor->ptCActorMovement->FindPath(dest,path,1,0,nullptr);
    if (result == PATH_RESULT_NOT_NECESSARY) return (NavCellGetStaticFlags(dest) & 1) != 0;
    if (result != PATH_RESULT_FOUND) return false;
    for (POS pos = path.GetHeadPosition(); pos;)
    {
        const auto &point = path.GetNext(pos);
        if (hypotf(point.x-origin.x,point.y-origin.y) < 2) continue;
        dx=point.x-origin.x;
        dy=point.y-origin.y;
        return true;
    }
    return false;
}

static void CampaignScenes(const std::string &base, SWorldID world)
{
    static size_t known; static SWorldID last;
    std::vector<SceneCommonData *> list;
    SceneCommonDataIterator it; SceneCommonData *s;
    while (SceneCommonDataArrayIterate(it, s, SkipHolodeckScenes)) if (s->idSWorld == world) list.push_back(s);
    if (list.size() == known && last == world) return;
    known = list.size(); last = world;
    FILE *f = fopen((base+"scenes").c_str(),"a");
    if (!f) return;
    fprintf(f, "WORLD %d %s %zu\n", (int)world, SNOToString(WORLD_SNO, WorldCommonGetWorldSNO(world)).str(), list.size());
    for (auto *c : list)
    {
        const auto *z = c->ptNavZoneInst;
        if (!z) continue;
        ScopedNavZoneDefLock lock(z);
        const auto *d = z ? z->GetZoneDef() : nullptr;
        fprintf(f, "S %d %s %.1f %.1f %.1f %.1f parent %d def %d cells %u\n", (int)c->idSScene, SNOToString(SCENE_SNO, c->snoScene).str(),
                z ? z->wpWorldMin.x : 0, z ? z->wpWorldMin.y : 0, z ? z->wpWorldMax.x : 0, z ? z->wpWorldMax.y : 0,
                (int)c->idSSceneParent, d != nullptr, d ? d->uNavCellCount : 0);
    }
    fclose(f);
}

static void CampaignTick()
{
    static const char *dir = getenv("D3_CAMPAIGN_QA");
    if (!dir || !*dir) return;
    using namespace std::chrono;
    static int64_t next;
    const int64_t now = nnosGetSystemTick();
    if (now < next) return;
    next = now + 50000000;
    d3_campaign_qa_pad(0,0,-1,0);
    // The client runs at most two steps a frame, but the server has no such limit. With a
    // quick clock the hero would walk in slow motion among monsters at full pace.
    if (d3_clock_speed() > 1) CGameGlobalsGet().dwFlags |= 1 << CGAMEGLOBALS_CLOCK_SLIP_DISABLED_BIT;
    if (!sgtMinimapGlobals || CGameLoadingScreenIsEnabled() ||
        Console::Online::PartyGetOnlineState() != Console::Online::PARTY_OFFLINE ||
        Console::Online::GetNetworkMode() != Console::Online::NET_OFFLINE) return;
    auto *player = LocalPlayerGet();
    if (!player || PlayerGetFirstInGame() != player || PlayerGetNextInGame(player)) return;
    auto *hero = ACDTryToGet(player->idPlayerACD);
    if (!hero || !hero->IsInWorld()) return;
    const auto here = hero->GetPlace();
    const auto p = here.wp;
    static const std::string base = std::string(dir) + "/";
    const auto tick = now / 1000000;
    FILE *f = fopen((base+"observe.tmp").c_str(),"w");
    if (!f) return;
    fprintf(f,"%lld %d %.2f %.2f %.2f %.1f %.1f %d %d %s\n",(long long)tick,(int)here.idSWorld,p.x,p.y,p.z,
            hero->AttributesGetFloat(FastAttribKey(ATTRIBUTE_HITPOINTS_CUR)),
            hero->AttributesGetFloat(FastAttribKey(ATTRIBUTE_HITPOINTS_MAX_TOTAL)),
            hero->AttributesGetInt(FastAttribKey(ATTRIBUTE_LEVEL)),(int)hero->IsAlive(),
            SNOToString(ACTOR_SNO,hero->GetActorSNO()).str());
    CampaignScenes(base, here.idSWorld);
    CampaignQuests(base);
    IVector2D size;
    ACDInventorySlotGetSize(SLOT_PLAYER_BACKPACK, size);
    fprintf(f,"I %d %d\n", ACDInventoryGetNumFilledSlots(*hero,SLOT_PLAYER_BACKPACK), size.x*size.y);
    CampaignGear::List(f, hero, tick);
    const bool dump = CampaignGear::Requests(base, player, hero);
    fprintf(f, "W %d %s\n", (int)GameGetCurrentAct(),
            SNOToString(WORLD_SNO, WorldCommonGetWorldSNO(here.idSWorld)).str());
    const SNO area = ACDGetLevelArea(*hero);
    if (area != SNO_NONE) fprintf(f, "V %s\n", SNOToString(LEVELAREA_SNO, area).str());
    CampaignObjectives(f);
    if (auto *markers = sgtMinimapGlobals->ptListServerMarkers)
    {
        POS pos = markers->GetStartAssoc();
        uint32 key;
        MarkerInfo marker;
        while (pos)
        {
            markers->GetNextAssoc(pos, key, marker);
            if (marker.tPlace.idSWorld == here.idSWorld && !marker.m_bIsPing && marker.m_snoQuestSource != SNO_NONE)
                fprintf(f, "P %d %.2f %.2f %.2f\n", (int)marker.m_snoQuestSource,
                        marker.tPlace.wp.x, marker.tPlace.wp.y, marker.tPlace.wp.z);
            else if (marker.tPlace.idSWorld != here.idSWorld && !marker.m_bIsPing && marker.m_snoQuestSource != SNO_NONE)
                fprintf(f, "X %d %s %.2f %.2f\n", (int)marker.m_snoQuestSource,
                        SNOToString(WORLD_SNO, WorldCommonGetWorldSNO(marker.tPlace.idSWorld)).str(), marker.tPlace.wp.x, marker.tPlace.wp.y);
        }
    }
    const int buttons[] = {0,1,3,2,6,7,8,9,13,15,12,14,10,11,4,5};
    const unsigned potion = (unsigned)Controller::GetPotionButton(player);
    const int controller = player->nControllerIndex;
    const bool revive = !hero->IsAlive() && UIMultiplayerDeathMenu::Console::IsActiveForController(controller)
        && !UIMultiplayerDeathMenu::Console::PlayerHasResTimer(controller);
    CampaignGear::Skills(f, player, hero, buttons);
    fprintf(f, "O %d\n", (int)Console::Screens::IsScreenSetOpen());
    fprintf(f,"U %d %d %d\n", (int)UIConversation::IsUIBlockingConversationPlaying(),
            potion < 16 ? buttons[potion] : -1, (int)revive);
    if (hero->IsAlive())
    {
        for (int i=0;i<16;++i)
        {
            const float angle = i * 0.39269908f;
            auto probe = here;
            int distance=0;
            for (int r=3;r<=24;r+=3)
            {
                probe.wp.x=p.x+r*cosf(angle);
                probe.wp.y=p.y+r*sinf(angle);
                if (!(NavCellGetStaticFlags(probe)&1)) break;
                distance=r;
            }
            fprintf(f,"R %d %d\n",i,distance);
        }
    }
    static CampaignNav::Plan plan;
    if (dump)
    {
        plan.map.Dump((base+"floor").c_str());
        // Also everything that exists, for a quest that waits for something that cannot be seen.
        if (FILE *m = fopen((base+"monsters").c_str(), "a"))
        {
            ACDIterator each;
            while (ActorCommonDataIterate(each))
            {
                auto *a = each.ptElement;
                if (!a || a->IsItem() || !a->IsInWorld()) continue;
                const auto at = a->GetPlace();
                fprintf(m, "%lld %u %d in%d hid%d live%d tgt%d foe%d hp%.0f %.1f %.1f %.1f %s\n", (long long)tick, (unsigned)a->id,
                        (int)at.idSWorld, a->IsInWorld(), a->IsHidden(), a->IsAlive(), a->IsTargetable(), ACDIsHostile(*hero,*a,FALSE),
                        a->AttributesGetFloat(FastAttribKey(ATTRIBUTE_HITPOINTS_CUR)), at.wp.x, at.wp.y, at.wp.z,
                        SNOToString(ACTOR_SNO,a->GetActorSNO()).str());
            }
            fclose(m);
        }
    }
    fprintf(f, "N %d %d %.1f %.1f %.1f %d\n", plan.mode, plan.result, plan.left, plan.target.x, plan.target.y, plan.sweeps);
    if (auto *g = QuestsGetQuestGlobals())
    {
        POS pos = g->tQuestInstanceList.GetHeadPosition();
        while (pos)
        {
            auto &q = g->tQuestInstanceList.GetNext(pos);
            if (q.eInstanceState == QUEST_INSTANCE_ACTIVE || q.eInstanceState == QUEST_INSTANCE_COMPLETED)
                fprintf(f,"Q %d %d %d %d %d %d %s\n",(int)q.snoQuest,q.nCurrentStepUID,(int)q.eInstanceState,
                        q.arObjectiveState[0],q.arObjectiveState[1],q.arObjectiveState[2],SNOToString(QUEST_SNO,q.snoQuest).str());
        }
    }
    const auto &m = sgtMinimapGlobals->tObjectiveMarker.tPlace;
    if (m.idSWorld == here.idSWorld) fprintf(f,"M %.2f %.2f %.2f\n",m.wp.x,m.wp.y,m.wp.z);
    ACDIterator it;
    while (ActorCommonDataIterate(it))
    {
        auto *a = it.ptElement;
        if (!a || a == hero || !a->IsInWorld() || a->IsHidden()) continue;
        const auto place = a->GetPlace();
        if (place.idSWorld != here.idSWorld) continue;
        const auto *way = a->IsGizmo() ? a->ptResolvedDest : nullptr;
        // Doors to other places and people with news can be planned for from any distance.
        if (WorldPlaceDistanceSquared(place,here) > 65*65 && !way && !sIsQuestActor(a)) continue;
        // A barricade across the way is listed as an enemy once it is in reach: it only gives way to blows.
        const auto what = SNOToString(ACTOR_SNO,a->GetActorSNO());
        const bool barred = a->IsGizmo() && a->IsTargetable() && (strstr(what.str(),"Barricade") || strstr(what.str(),"Breakable_Wall") || strstr(what.str(),"Destructable")) &&
                            WorldPlaceDistanceSquared(place,here) < 17*17;
        const bool enemy = barred || (a->IsMonster() && a->IsAlive() && a->IsTargetable() && ACDIsHostile(*hero,*a,FALSE));
        const bool usable = a->IsGizmo() && a->IsOperatableGizmo(hero->id,FALSE);
        const bool quest = sIsQuestActor(a) || sHasConversation(a,player->nPlayerIndex);
        if (!enemy && !usable && !quest && !a->IsNPC() && !a->IsItem()) continue;
        if (enemy && strstr(what.str(), "Boss"))  // how far a boss fight has come
            fprintf(f, "H %u %.0f %.0f\n", (unsigned)a->id, a->AttributesGetFloat(FastAttribKey(ATTRIBUTE_HITPOINTS_CUR)),
                    a->AttributesGetFloat(FastAttribKey(ATTRIBUTE_HITPOINTS_MAX_TOTAL)));
        const float reach = plan.Reach({place.wp.x,place.wp.y}, place.wp.z);
        if (reach >= 0) fprintf(f,"L %u %.1f\n",(unsigned)a->id,reach);
        if (way) fprintf(f, "D %u %s %s\n", (unsigned)a->id, SNOToString(WORLD_SNO, way->snoWorld).str(),
                         way->snoDestLevelArea != SNO_NONE ? SNOToString(LEVELAREA_SNO, way->snoDestLevelArea).str() : "-");
        if (const int news = a->AttributesGetInt(MakeAttribKey(ATTRIBUTE_CONVERSATION_ICON, player->nPlayerIndex)))
            fprintf(f, "C %u %d %d\n", (unsigned)a->id, news, (int)sIsQuestActor(a));  // what the sign over the head is
        fprintf(f,"A %u %c %d %.2f %.2f %.2f %s\n",(unsigned)a->id,enemy?'E':usable?'G':a->IsItem()?'I':'N',
                (int)quest,place.wp.x,place.wp.y,place.wp.z,what.str());
    }
    if (fclose(f) || rename((base+"observe.tmp").c_str(),(base+"observe").c_str())) return;
    f = fopen((base+"pad").c_str(),"r");
    if (!f) return;
    long long seen;
    int world, button, mode = 0, dodge = 0;
    float dx,dy,gx=0,gy=0,gz=1e9f;
    // Old commands are dropped. The pilot answers in real time, so the limit follows the clock's speed.
    const long long stale = (long long)fmax(220, 100 * d3_clock_speed());
    int fields = fscanf(f,"%lld %d %f %f %d %d %f %f %d %f",&seen,&world,&dx,&dy,&button,&mode,&gx,&gy,&dodge,&gz);
    fclose(f);
    if ((fields != 5 && fields != 10) || mode < 0 || mode > 3 || !isfinite(gx) || !isfinite(gy) || world != (int)here.idSWorld || seen > tick || tick-seen > stale ||
        !isfinite(dx) || !isfinite(dy) || fabsf(dx)>10000 || fabsf(dy)>10000 || button < -1 || button > 15) return;
    Vector2D from,to;
    int x=0,y=0;
    float len = hypotf(dx,dy);
    // With a destination (1), or asked to explore (2, or 3 towards a place), the route
    // comes from the planner. Otherwise the stick follows the pilot's own heading.
    const bool routed = hero->IsAlive() && plan.Steer(tick, here.idSWorld, {p.x,p.y}, mode, {gx,gy}, gz < 1e8f ? gz : NAN, dx, dy);
    if (routed) len = hypotf(dx,dy);
    if (!routed && len > 7 && hero->IsAlive())
    {
        float tx=dx*fminf(1,32/len),ty=dy*fminf(1,32/len);
        if (CampaignLeg(player,here,tx,ty))
        {
            dx=tx;
            dy=ty;
            len=hypotf(dx,dy);
        }
    }
    if (len > .01f && WorldPointToScreenPoint(p,from,-1) &&
        WorldPointToScreenPoint(Vector3D(p.x+dx*10/len,p.y+dy*10/len,p.z),to,-1))
    {
        float sx=to.x-from.x,sy=from.y-to.y;
        float scale=30000.f/fmaxf(1.f,hypotf(sx,sy));
        x=int(sx*scale);
        y=int(sy*scale);
    }
    d3_campaign_qa_pad(x,y,button,1);
    d3_campaign_qa_dodge(dodge ? x : 0, dodge ? y : 0);
}
