// The overlay's font has the letters of the game's languages (issue 529). No save, renderer or
// game required, but the system's fonts are: `d3_overlay_font_test european` skips the Chinese,
// Japanese and Korean ones, which not every Linux has.
#include "host/overlay_font.h"
#include "imgui.h"
#include "imgui_internal.h"
#include <cstdio>
#include <cstring>

static void Frame(const char * text, const char * language)
{
    D3OverlayFontsUpdate(language);
    ImGui::NewFrame();
    ImGui::TextUnformatted(text);
    ImGui::Render();
}

int main(int argc, char ** argv)
{
    ImGui::CreateContext();
    ImGuiIO & io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = {1280, 720};
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
    if (!D3OverlayFonts())
    {
        return 1;
    }
    static const struct { const char * language; const char * text; } kTexts[] = {
        {"plPL", u8"AZaz09?ÀÿŒœ ĄąĆćĘęŁłŃńÓóŚśŹźŻż"},
        {"ruRU", u8"АБВГДЕЁЖЗИЙКЛМНОПРСТУФХЦЧШЩЪЫЬЭЮЯабвгдеёжзийклмнопрстуфхцчшщъыьэюя"},
        {"koKR", u8"게임플레이 비디오 소리 멀티플레이"},
        {"jpJP", u8"ゲームプレイ 映像 サウンド マルチプレイヤー、設定「表示」"},
        {"zhTW", u8"遊戲 顯示 音效 多人連線 控制"},
        {"zhCN", u8"游戏 显示 声音 多人游戏 控制"},
    };
    const size_t count = argc > 1 && strcmp(argv[1], "european") == 0 ? 2 : sizeof(kTexts) / sizeof(kTexts[0]);
    int missing = 0;
    for (size_t i = 0; i < count; i++)
    {
        const int before = io.Fonts->Sources.Size;
        // The first frame finds the letters missing, the second has their font.
        Frame(kTexts[i].text, kTexts[i].language);
        Frame(kTexts[i].text, kTexts[i].language);
        if (i < 2 && io.Fonts->Sources.Size != before)
        {
            fprintf(stderr, "FAILED: %s loaded another font\n", kTexts[i].language);
            missing++;
        }
        for (const char * p = kTexts[i].text; *p;)
        {
            unsigned int c = 0;
            p += ImTextCharFromUtf8(&c, p, nullptr);
            if (!io.Fonts->Fonts[0]->IsGlyphInFont(static_cast<ImWchar>(c)))
            {
                fprintf(stderr, "FAILED: %s: no letter U+%04X\n", kTexts[i].language, c);
                missing++;
            }
        }
    }
    // A letter no font has must not be looked for again each frame.
    Frame(u8"\uFFEF", nullptr);
    Frame(u8"\uFFEF", nullptr);
    const int all = io.Fonts->Sources.Size;
    Frame(u8"\uFFEF", nullptr);
    if (io.Fonts->Sources.Size != all)
    {
        fprintf(stderr, "FAILED: fonts were added again\n");
        missing++;
    }
    ImGui::DestroyContext();
    if (!missing)
    {
        puts("overlay font: ok");
    }
    return missing != 0;
}
