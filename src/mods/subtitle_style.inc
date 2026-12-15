// Appended to the decomp's X/Client/Cutscene.cpp by patches/X/Client/Cutscene.cpp.patch.
uint32 D3ModSubtitleFontSize(uint32 dwSize)
{
    if (d3_mod_has("subtitle_size", "huge")) return (dwSize * 8 + 2) / 5;
    if (d3_mod_has("subtitle_size", "large")) return (dwSize * 13 + 5) / 10;
    return dwSize;
}
// Film subtitles scale the glyphs instead: their font has no bigger point sizes.
float D3ModSubtitleScale()
{
    if (d3_mod_has("subtitle_size", "huge")) return 1.6f;
    if (d3_mod_has("subtitle_size", "large")) return 1.3f;
    return 1.0f;
}
