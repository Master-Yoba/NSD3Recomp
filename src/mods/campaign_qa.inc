// Client-only observer and expiring virtual controller for offline campaign QA.
#include "X/Client/Camera/CameraManager.h"
#include "X/Client/Console/Online.h"
#include "X/Common/Quests/Quests.h"
#include "X/Common/ActorInventory.h"
#include "X/Common/Attributes/FastAttribute.h"
#include "X/Common/SNO/SNOFiles.h"
#include "X/Client/Movement/CActorMovement.h"
#include "X/Client/UserInterface/Interface/UIConversations.h"
#include "X/Common/Nav/NavCellPath.h"
#include "X/Common/Nav/NavZone.h"
#include "X/Common/GameCommonData.h"
#include "X/Common/World.h"
#include <chrono>
#include <string>

extern "C" void d3_campaign_qa_pad(int, int, int, int);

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

static void CampaignTick()
{
    static const char *dir = getenv("D3_CAMPAIGN_QA");
    if (!dir || !*dir) return;
    using namespace std::chrono;
    static steady_clock::time_point next;
    auto now = steady_clock::now();
    if (now < next) return;
    next = now + milliseconds(50);
    d3_campaign_qa_pad(0,0,-1,0);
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
    const auto tick = duration_cast<milliseconds>(now.time_since_epoch()).count();
    FILE *f = fopen((base+"observe.tmp").c_str(),"w");
    if (!f) return;
    fprintf(f,"%lld %d %.2f %.2f %.2f %.1f %.1f %d %d %s\n",(long long)tick,(int)here.idSWorld,p.x,p.y,p.z,
            hero->AttributesGetFloat(FastAttribKey(ATTRIBUTE_HITPOINTS_CUR)),
            hero->AttributesGetFloat(FastAttribKey(ATTRIBUTE_HITPOINTS_MAX_TOTAL)),
            hero->AttributesGetInt(FastAttribKey(ATTRIBUTE_LEVEL)),(int)hero->IsAlive(),
            SNOToString(ACTOR_SNO,hero->GetActorSNO()).str());
    IVector2D size;
    ACDInventorySlotGetSize(SLOT_PLAYER_BACKPACK, size);
    fprintf(f,"I %d %d\n", ACDInventoryGetNumFilledSlots(*hero,SLOT_PLAYER_BACKPACK), size.x*size.y);
    fprintf(f, "W %d %s\n", (int)GameGetCurrentAct(),
            SNOToString(WORLD_SNO, WorldCommonGetWorldSNO(here.idSWorld)).str());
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
        }
    }
    const int buttons[] = {0,1,3,2,6,7,8,9,13,15,12,14,10,11,4,5};
    const unsigned potion = (unsigned)Controller::GetPotionButton(player);
    const int controller = player->nControllerIndex;
    const bool revive = !hero->IsAlive() && UIMultiplayerDeathMenu::Console::IsActiveForController(controller)
        && !UIMultiplayerDeathMenu::Console::PlayerHasResTimer(controller);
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
        if (place.idSWorld != here.idSWorld || WorldPlaceDistanceSquared(place,here)>65*65) continue;
        const bool enemy = a->IsMonster() && a->IsAlive() && a->IsTargetable() && ACDIsHostile(*hero,*a,FALSE);
        const bool usable = a->IsGizmo() && a->IsOperatableGizmo(hero->id,FALSE);
        const bool quest = sIsQuestActor(a) || sHasConversation(a,player->nPlayerIndex);
        if (!enemy && !usable && !quest && !a->IsNPC() && !a->IsItem()) continue;
        fprintf(f,"A %u %c %d %.2f %.2f %.2f %s\n",(unsigned)a->id,enemy?'E':usable?'G':a->IsItem()?'I':'N',
                (int)quest,place.wp.x,place.wp.y,place.wp.z,SNOToString(ACTOR_SNO,a->GetActorSNO()).str());
    }
    if (fclose(f) || rename((base+"observe.tmp").c_str(),(base+"observe").c_str())) return;
    f = fopen((base+"pad").c_str(),"r");
    if (!f) return;
    long long seen;
    int world, button;
    float dx,dy;
    int fields = fscanf(f,"%lld %d %f %f %d",&seen,&world,&dx,&dy,&button);
    fclose(f);
    if (fields != 5 || world != (int)here.idSWorld || seen > tick || tick-seen > 220 ||
        !isfinite(dx) || !isfinite(dy) || fabsf(dx)>10000 || fabsf(dy)>10000 || button < -1 || button > 15) return;
    Vector2D from,to;
    int x=0,y=0;
    float len = hypotf(dx,dy);
    if (len > 7 && hero->IsAlive())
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
}
