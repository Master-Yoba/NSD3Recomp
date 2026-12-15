// Appended to the decomp's X/Client/Input/InputNX64.cpp by patches/X/Client/Input/InputNX64.cpp.patch.
uint64_t D3ModNpadMaskForButton(int32 eButton)
{
    uint64_t qwMask = 0;
    for ( int i = 0; i < MAX_BUTTON; i++ )
    {
        const NpadButtonMap & tMap = NPAD_JOY_FULL_MAP[MAP_GAME][i];
        if ( (int32)tMap.uButtonIndex == eButton )
            qwMask |= (uint64_t)tMap.tNpadMask._storage[0];
    }
    return qwMask;
}
