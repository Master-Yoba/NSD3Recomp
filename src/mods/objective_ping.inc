// Appended to the decomp's X/Client/UserInterface/Interface/UIMinimap.cpp by patches/X/Client/UserInterface/Interface/UIMinimap.cpp.patch.
#include "X/Client/Sound/Sound.h"
#include <stdio.h>
#include <math.h>
void D3ModObjectivePing()
{
    if (!d3_mod_on("objective_ping") || !sgtMinimapGlobals || !sgtMinimapGlobals->ptListServerMarkers)
        return;
    static uint32 s_dwNext;
    const uint32 dwNow = CGameGetClientTicks();
    if ((int32)(s_dwNext - dwNow) > 0 && s_dwNext - dwNow < 600)
        return;
    s_dwNext = dwNow + 180;
    ActorCommonData * ptACDPlayer = ACDTryToGet(LocalPlayerACDGet());
    const RActor * ptRActorPlayer = RActorTryToGet(LocalPlayerRActorGet());
    if (!ptACDPlayer || !ptRActorPlayer)
        return;
    const WorldPlace tPlayerLoc = ptACDPlayer->GetPlace();
    const SWorldID idSWorld = CGameGetCurrentSWorldID();
    MarkerInfoList * ptList = sgtMinimapGlobals->ptListServerMarkers;
    POS pos = ptList->GetStartAssoc();
    uint32 nKey;
    MarkerInfo tMarker;
    BOOL fFound = FALSE, fBestQuest = FALSE;
    float flBestSq = 0.0f;
    Vector3D wpBest;
    while (pos)
    {
        ptList->GetNextAssoc(pos, nKey, tMarker);
        if (tMarker.tPlace.idSWorld != idSWorld || !tMarker.m_bCanBecomeArrow || tMarker.m_bIsPing)
            continue;
        const BOOL fQuest = tMarker.m_snoQuestSource != SNO_NONE;
        const float dx = tMarker.tPlace.wp.x - tPlayerLoc.wp.x, dy = tMarker.tPlace.wp.y - tPlayerLoc.wp.y;
        const float flSq = dx * dx + dy * dy;
        if (fFound && (fBestQuest && !fQuest))
            continue;
        if (!fFound || (fQuest && !fBestQuest) || flSq < flBestSq)
        {
            fFound = TRUE;
            fBestQuest = fQuest;
            flBestSq = flSq;
            wpBest = tMarker.tPlace.wp;
        }
    }
    static int s_nLogged = -1;
    if (s_nLogged != (fFound ? 1 : 0))
    {
        s_nLogged = fFound ? 1 : 0;
        fprintf(stderr, "objective ping: %s\n", fFound ? (fBestQuest ? "quest objective" : "map marker") : "nothing to point at");
    }
    if (!fFound || flBestSq < 6.0f * 6.0f)
        return;
    if (flBestSq < 30.0f * 30.0f)
        s_dwNext = dwNow + 90;
    const float flDist = sqrtf(flBestSq);
    const float flStep = flDist < 20.0f ? flDist : 20.0f;
    Vector3D wpSound = tPlayerLoc.wp;
    wpSound.x += (wpBest.x - tPlayerLoc.wp.x) / flDist * flStep;
    wpSound.y += (wpBest.y - tPlayerLoc.wp.y) / flDist * flStep;
    PlaySoundOptions tOptions;
    tOptions.eContext = ptRActorPlayer->eContext;
    tOptions.pwp = &wpSound;
    SoundManager::PlaySound(GlobalSNOGet(GLOBALSNO_SOUND_COLLECTIBLE_LANDING), tOptions);
}
