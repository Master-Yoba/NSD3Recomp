// Appended to the decomp's X/Client/CPlayer.cpp by patches/X/Client/CPlayer.cpp.patch.
#include <stdio.h>
#include <math.h>
void D3ModLootPing()
{
    const char * szMode = d3_mod_str("loot_ping");
    const int32 nMin = strcmp(szMode, "magic") == 0 ? 1 : strcmp(szMode, "rare") == 0 ? 2 : strcmp(szMode, "legendary") == 0 ? 3 : 0;
    if (nMin == 0)
        return;
    static uint32 s_dwNext;
    const uint32 dwNow = CGameGetClientTicks();
    if ((int32)(s_dwNext - dwNow) > 0 && s_dwNext - dwNow < 600)
        return;
    s_dwNext = dwNow + 120;
    ActorCommonData * ptACDPlayer = ACDTryToGet(LocalPlayerACDGet());
    if (!ptACDPlayer)
        return;
    const Vector3D wpPlayer = ptACDPlayer->GetPlace().wp;
    // Every item lying in sight, not only those whose name tag is showing: on console the tags
    // (and so the item text list) last only a few seconds after the drop.
    const RActor * ptBest = NULL;
    int32 nBest = 0;
    float flBestDist = 0.0f;
    SNO snoBest = SNO_NONE;
    RActorIDListPooled & listRActors = RActorGetMainList();
    POS pos = listRActors.GetHeadPosition();
    while (pos)
    {
        const RActor * ptRActor = RActorTryToGet((RActorID)listRActors.GetNext(pos));
        if (!ptRActor || !((ptRActor->dwVisibilityFlags >> RACTOR_VISIBLE_BIT) & 1))
            continue;
        ActorCommonData * ptACD = ACDTryToGet(ptRActor->idACD);
        if (!ptACD || !ptACD->IsItem() || ptACD->TryToGetInventoryLocation() || ItemIsGlyph(*ptACD) ||
            ItemHasLabel(ptACD->hGB.gbid, ITL_GOLD))
            continue;
        if (Vector3D::DistanceSquared(ptRActor->tLocation.tWorldLocation.transform.wp, wpPlayer) > 60.0f * 60.0f)
            continue;
        const ItemQualityLevel eIQL = ItemGetDisplayedQualityLevel(*ptACD);
        int32 nRank = 0;
        SNO sno = SNO_NONE;
        if (eIQL == IQL_LEGENDARY || eIQL == IQL_DISPLAY_AS_SET_ITEM)
        {
            nRank = 3;
            sno = GlobalSNOGet(eIQL == IQL_LEGENDARY ? GLOBALSNO_SOUND_LEGENDARY_LANDING : GLOBALSNO_SOUND_SET_LANDING);
        }
        else if (eIQL >= IQL_RARE_AFFIX_START && eIQL <= IQL_RARE_AFFIX_END)
        {
            nRank = 2;
            sno = GlobalSNOGet(GLOBALSNO_SOUND_RARE_LANDING);
        }
        else if (eIQL >= IQL_MAGIC_AFFIX_START && eIQL <= IQL_MAGIC_AFFIX_END)
        {
            nRank = 1;
            sno = GlobalSNOGet(GLOBALSNO_SOUND_MAGIC_LANDING);
        }
        if (nRank < nMin || nRank < nBest)
            continue;
        const float flDist = Vector3D::DistanceSquared(ptRActor->tLocation.tWorldLocation.transform.wp, wpPlayer);
        if (nRank > nBest || flDist < flBestDist)
        {
            ptBest = ptRActor;
            nBest = nRank;
            flBestDist = flDist;
            snoBest = sno;
        }
    }
    if (!ptBest || snoBest == SNO_NONE)
        return;
    PlaySoundOptions tOptions;
    tOptions.eContext = ptBest->eContext;
    tOptions.pwp = &ptBest->tLocation.tWorldLocation.transform.wp;
    SoundManager::PlaySound(snoBest, tOptions);
    static ACDID s_idLogged = ACDID_INVALID;
    if (s_idLogged != ptBest->idACD)
    {
        s_idLogged = ptBest->idACD;
        fprintf(stderr, "loot ping: rank %d item, %.0f units away\n", nBest, sqrtf(flBestDist));
    }
}
