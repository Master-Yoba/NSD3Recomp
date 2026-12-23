// The overlay menu's font (overlay_font.h). Dear ImGui's built-in font has only Western European
// letters, and the Options rows show the game's own text: in Russian they were all question marks
// (issue 529). Fonts of the system's are merged in behind it for the letters it lacks: one for
// Cyrillic, Polish and Greek from the start, and the Chinese, Japanese and Korean ones (10 to 20
// MB each) only once such a letter is shown. ImGui makes a letter's picture when it is first
// shown, so no ranges are listed.
#include "host/overlay_font.h"

#include "imgui.h"
#include "imgui_internal.h"

#include <filesystem>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <system_error>
#include <vector>

namespace {

namespace fs = std::filesystem;

enum Script { LETTERS, JAPANESE, KOREAN, SIMPLIFIED, TRADITIONAL, SCRIPTS };
const char * const kScriptNames[SCRIPTS] = {"Cyrillic", "Japanese", "Korean", "Simplified Chinese", "Traditional Chinese"};

// A font file, and which of a collection's (.ttc) fonts.
struct Candidate
{
    const char * name;
    int index;
};

// The fonts for each script, the best first.
const std::vector<Candidate> & Candidates(Script script)
{
#if defined(_WIN32)
    static const std::vector<Candidate> s_fonts[SCRIPTS] = {
        {{"segoeui.ttf", 0}, {"arial.ttf", 0}, {"tahoma.ttf", 0}},
        {{"YuGothM.ttc", 0}, {"meiryo.ttc", 0}, {"msgothic.ttc", 0}},
        {{"malgun.ttf", 0}, {"gulim.ttc", 0}},
        {{"msyh.ttc", 0}, {"simsun.ttc", 0}},
        {{"msjh.ttc", 0}, {"mingliu.ttc", 0}},
    };
#elif defined(__APPLE__)
    // Arial Unicode has all four.
    static const std::vector<Candidate> s_fonts[SCRIPTS] = {
        {{"Arial.ttf", 0}, {"Helvetica.ttc", 0}, {"Arial Unicode.ttf", 0}},
        {{"Arial Unicode.ttf", 0}},
        {{"Arial Unicode.ttf", 0}, {"AppleSDGothicNeo.ttc", 0}},
        {{"Arial Unicode.ttf", 0}, {"Hiragino Sans GB.ttc", 0}, {"STHeiti Light.ttc", 0}},
        {{"Arial Unicode.ttf", 0}, {"STHeiti Light.ttc", 0}},
    };
#else
    // Noto Sans CJK's collection holds Japanese, Korean, Simplified and Traditional, in that order.
    static const std::vector<Candidate> s_fonts[SCRIPTS] = {
        {{"NotoSans-Regular.ttf", 0}, {"DejaVuSans.ttf", 0}, {"LiberationSans-Regular.ttf", 0}, {"NotoSans[wght].ttf", 0},
         {"AdwaitaSans-Regular.ttf", 0}, {"Ubuntu-R.ttf", 0}, {"Ubuntu[wdth,wght].ttf", 0}, {"FreeSans.ttf", 0}},
        {{"NotoSansCJK-Regular.ttc", 0}, {"NotoSansCJKjp-Regular.otf", 0}, {"NotoSansJP-Regular.otf", 0},
         {"TakaoPGothic.ttf", 0}, {"ipagp.ttf", 0}, {"DroidSansFallbackFull.ttf", 0}, {"wqy-microhei.ttc", 0}},
        {{"NotoSansCJK-Regular.ttc", 1}, {"NotoSansCJKkr-Regular.otf", 0}, {"NotoSansKR-Regular.otf", 0},
         {"NanumGothic.ttf", 0}, {"DroidSansFallbackFull.ttf", 0}, {"wqy-microhei.ttc", 0}},
        {{"NotoSansCJK-Regular.ttc", 2}, {"NotoSansCJKsc-Regular.otf", 0}, {"NotoSansSC-Regular.otf", 0},
         {"wqy-microhei.ttc", 0}, {"wqy-zenhei.ttc", 0}, {"DroidSansFallbackFull.ttf", 0}},
        {{"NotoSansCJK-Regular.ttc", 3}, {"NotoSansCJKtc-Regular.otf", 0}, {"NotoSansTC-Regular.otf", 0},
         {"wqy-microhei.ttc", 0}, {"wqy-zenhei.ttc", 0}, {"DroidSansFallbackFull.ttf", 0}},
    };
#endif
    return s_fonts[script];
}

std::vector<std::string> Folders()
{
#if defined(_WIN32)
    const char * windows = getenv("WINDIR");
    return {std::string(windows ? windows : "C:\\Windows") + "\\Fonts"};
#elif defined(__APPLE__)
    return {"/System/Library/Fonts", "/Library/Fonts"};
#else
    std::vector<std::string> folders = {"/usr/share/fonts", "/usr/local/share/fonts", "/run/host/fonts",
                                        "/run/current-system/sw/share/X11/fonts"};
    if (const char * home = getenv("HOME"))
    {
        folders.push_back(std::string(home) + "/.local/share/fonts");
        folders.push_back(std::string(home) + "/.fonts");
    }
    return folders;
#endif
}

// Where each candidate is (empty: not installed), looking in the folders and those in them.
std::vector<std::string> Find(const std::vector<Candidate> & candidates)
{
    std::vector<std::string> found(candidates.size());
    for (const std::string & folder : Folders())
    {
        std::error_code error;
        fs::recursive_directory_iterator it(folder, fs::directory_options::skip_permission_denied, error);
        for (; !error && it != fs::recursive_directory_iterator(); it.increment(error))
        {
            // u8string: path::string throws on Windows for a name outside the code page.
            const auto name = it->path().filename().u8string();
            for (size_t i = 0; i < candidates.size(); i++)
            {
                if (found[i].empty() && std::string(name.begin(), name.end()) == candidates[i].name)
                {
                    const auto path = it->path().u8string();
                    found[i].assign(path.begin(), path.end());
                }
            }
        }
    }
    return found;
}

// ImGui fits a font to the text size by its line height, which differs from font to font. The
// scale that makes its letters as tall as the built-in font's: its line height over its em, less
// a little. 0: not a font ImGui can draw (it asserts on those).
float LetterScale(const unsigned char * data, size_t size, int index)
{
    const auto u16 = [&](size_t at) { return at + 2 <= size ? data[at] << 8 | data[at + 1] : 0; };
    const auto u32 = [&](size_t at) { return static_cast<size_t>(u16(at)) << 16 | static_cast<size_t>(u16(at + 2)); };
    size_t font = 0;
    if (size >= 12 && memcmp(data, "ttcf", 4) == 0)
    {
        if (static_cast<size_t>(index) >= u32(8))
        {
            return 0;
        }
        font = u32(12 + 4 * static_cast<size_t>(index));
    }
    else if (index != 0)
    {
        return 0;
    }
    size_t head = 0, hhea = 0, cmap = 0, shapes = 0;
    for (int i = 0, n = u16(font + 4); i < n; i++)
    {
        const size_t entry = font + 12 + 16 * static_cast<size_t>(i);
        if (entry + 16 > size)
        {
            return 0;
        }
        const auto is = [&](const char * tag) { return memcmp(data + entry, tag, 4) == 0; };
        size_t * table = is("head") ? &head : is("hhea") ? &hhea : is("cmap") ? &cmap :
                         is("glyf") || is("CFF ") ? &shapes : nullptr;
        if (table)
        {
            *table = u32(entry + 8);
        }
    }
    const int em = head ? u16(head + 18) : 0;
    const int line = hhea ? static_cast<short>(u16(hhea + 4)) - static_cast<short>(u16(hhea + 6)) : 0;
    return cmap && shapes && em > 0 && line > 0 ? 0.95f * line / em : 0;
}

struct Loaded
{
    std::string path;
    int index;
};
std::vector<Loaded> g_loaded;
bool g_tried[SCRIPTS];

// Merges in the first of the script's fonts that is installed and can be read.
bool Add(Script script)
{
    g_tried[script] = true;
    const std::vector<Candidate> & candidates = Candidates(script);
    const std::vector<std::string> paths = Find(candidates);
    for (size_t i = 0; i < candidates.size(); i++)
    {
        if (paths[i].empty())
        {
            continue;
        }
        const int index = candidates[i].index;
        for (const Loaded & l : g_loaded)
        {
            if (l.path == paths[i] && l.index == index)
            {
                return true;  // one font for several scripts
            }
        }
        size_t size = 0;
        void * data = ImFileLoadToMemory(paths[i].c_str(), "rb", &size);
        const float scale = data ? LetterScale(static_cast<unsigned char *>(data), size, index) : 0;
        if (scale <= 0)
        {
            IM_FREE(data);
            continue;
        }
        ImFontConfig config;
        config.MergeMode = true;
        config.FontNo = static_cast<ImU32>(index);
        config.ExtraSizeScale = scale;
        // ImGui keeps `data`, and frees it.
        if (ImGui::GetIO().Fonts->AddFontFromMemoryTTF(data, static_cast<int>(size), 0.0f, &config))
        {
            g_loaded.push_back({paths[i], index});
            return true;
        }
    }
    fprintf(stderr, "overlay: no system font found for %s; its letters show as question marks\n", kScriptNames[script]);
    return false;
}

// A last "font" with no letters, which ImGui asks only for those the others lack.
std::vector<ImWchar> g_wanted;

int Want(ImFontAtlas *, ImFontConfig *, ImWchar c)
{
    // Chinese, Japanese and Korean: Jamo, radicals to Hangul syllables, compatibility, full width.
    if ((c >= 0x1100 && c <= 0x11FF) || (c >= 0x2E80 && c <= 0xD7FF) || (c >= 0xF900 && c <= 0xFAFF) ||
        (c >= 0xFE30 && c <= 0xFE4F) || (c >= 0xFF00 && c <= 0xFFEF))
    {
        g_wanted.push_back(c);
    }
    return 0;
}

bool NoGlyph(ImFontAtlas *, ImFontConfig *, ImFontBaked *, void *, int, ImFontGlyph *, float *)
{
    return false;
}

// The script whose font to add for a letter: kana and Hangul say it themselves; Chinese
// characters look different in each, so the game's language decides. Then any not tried yet.
Script ScriptFor(ImWchar c, const char * language)
{
    const bool hangul = (c >= 0x1100 && c <= 0x11FF) || (c >= 0x3130 && c <= 0x318F) || (c >= 0xAC00 && c <= 0xD7FF);
    const bool kana = (c >= 0x3040 && c <= 0x30FF) || (c >= 0x31F0 && c <= 0x31FF) || (c >= 0xFF66 && c <= 0xFF9F);
    const auto is = [&](const char * code) { return language && strcmp(language, code) == 0; };
    const Script first = hangul ? KOREAN : kana ? JAPANESE : is("jpJP") ? JAPANESE : is("koKR") ? KOREAN :
                         is("zhTW") ? TRADITIONAL : SIMPLIFIED;
    for (Script script : {first, SIMPLIFIED, TRADITIONAL, JAPANESE, KOREAN})
    {
        if (!g_tried[script])
        {
            return script;
        }
    }
    return SCRIPTS;
}

}  // namespace

bool D3OverlayFonts()
{
    ImFontAtlas * fonts = ImGui::GetIO().Fonts;
    fonts->AddFontDefaultVector();
    const bool found = Add(LETTERS);

    static ImFontLoader s_want;
    s_want.Name = "wanted letters";
    s_want.FontSrcGetGlyphIndexFromCodepoint = Want;
    s_want.FontBakedLoadGlyph = NoGlyph;
    ImFontConfig config;
    config.MergeMode = true;
    config.FontLoader = &s_want;
    fonts->AddFont(&config);
    return found;
}

void D3OverlayFontsUpdate(const char * language)
{
    if (g_wanted.empty())
    {
        return;
    }
    std::vector<ImWchar> wanted;
    wanted.swap(g_wanted);
    ImFont * font = ImGui::GetIO().Fonts->Fonts[0];
    for (ImWchar c : wanted)
    {
        while (!font->IsGlyphInFont(c))
        {
            const Script script = ScriptFor(c, language);
            if (script == SCRIPTS)
            {
                break;
            }
            Add(script);
        }
    }
    g_wanted.clear();  // IsGlyphInFont asks Want too
}
