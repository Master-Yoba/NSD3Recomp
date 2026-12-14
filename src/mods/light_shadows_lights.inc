// Included at the end of the decomp's X/Client/Lights.cpp (patches/X/Client/Lights.cpp.patch),
// which alone knows the light list's layout. light_shadows (src/mods/light_shadows.cpp) picks the
// lights to shadow from the list the game lights its draws with (LightsPrepareRender's copy for
// the frame being drawn): each light's place, radius and colour, 8 floats a light.
extern "C" int d3_lights_for_shadows(float * pflOut, int nMax)
{
    CGame & tCGame = CGameGet();
    if (!tCGame.ptLightGlobals || !pflOut)
    {
        return 0;
    }
    const LightRenderData & tData = tCGame.ptLightGlobals->tRenderData[CGameAsyncGetRenderDataIndex(ASYNC_RENDER_DATA_DRAW)];
    int nCount = 0;
    for (uint32 i = 0; i < tData.dwDefaultContextLightCount && i < 256 && nCount < nMax; i++)
    {
        const LightState & tState = tData.tDefaultContextLights[i].tState;
        if (tState.eType != LIGHTTYPE_POINT && tState.eType != LIGHTTYPE_POINT_LINEAR)
        {
            continue;
        }
        float * pfl = pflOut + nCount++ * 8;
        pfl[0] = tState.wp.x;
        pfl[1] = tState.wp.y;
        pfl[2] = tState.wp.z;
        pfl[3] = tState.tInterpState.wdRadius;
        pfl[4] = tState.tInterpState.rgbavalDiffuse.r;
        pfl[5] = tState.tInterpState.rgbavalDiffuse.g;
        pfl[6] = tState.tInterpState.rgbavalDiffuse.b;
        pfl[7] = tState.tInterpState.wdInnerRadius;
    }
    return nCount;
}
