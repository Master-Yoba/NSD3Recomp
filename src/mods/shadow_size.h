// Shared resolution of Video > Shadow detail for the game and its settings menus.
#pragma once

#include "../compat/d3_mod_settings.h"

static inline int D3ModEffectiveShadowSize(bool bStart)
{
    const int nSize = bStart ? d3_mod_start_int("shadow_size", 0) : d3_mod_int("shadow_size", 0);
    if (nSize == -1)
    {
        return 2048;  // The explicit 2048 choice saved by the Options menu and launcher.
    }
    if (nSize == 1024 || nSize == 2048 || nSize == 4096)
    {
        return nSize;
    }
    // Old builds only had the Graphics list item. Keep it when no size is given.
    const bool bLegacy = bStart ? d3_mod_start_has("graphics", "Shadows") : d3_mod_has("graphics", "Shadows");
    return bLegacy ? 2048 : 1024;
}
