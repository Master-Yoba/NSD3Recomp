// Tests saved Shadow detail selections using the real settings reader/writer, Video rows
// and game render-size hook. No assets required (macOS or Linux):
//   out=$(mktemp -d); touch "$out/mod_defaults.inc"
//   c++ -std=c++17 -I src -I "$out" tools/test_shadow_size.cpp src/mods/settings_game.cpp \
//       src/host/mod_settings.cpp -pthread -o "$out/test_shadow_size" && "$out/test_shadow_size"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include <string>

using LPCSTR = const char *;
#include "mods/mod_rows.h"

using namespace D3ModRows;

static std::string g_dir;
extern "C" const char * d3_save_dir() { return g_dir.c_str(); }
extern "C" bool D3ModOptionsOverBackdrop() { return false; }
extern "C" bool D3ModOptionsInGame() { return false; }
int D3ModShadowSize();
size_t D3ModGraphicsBudget();

static int Check(int size, int next)
{
    const char * command = nullptr;
    for (const auto & row : kD3ModVideoRows)
    {
        if (strcmp(row[0], "Shadow detail") == 0)
        {
            command = row[1];
            break;
        }
    }
    D3ModRow row;
    if (!command || !sParseRow(command, row)) return 1;
    const int active = size == 1024 ? 0 : size == 2048 ? 1 : 2;
    if (D3ModShadowSize() != size ||
        sSetIndex(row, d3_mod_start_str(row.szName), true) != active ||
        sSetIndex(row, d3_mod_str(row.szName)) != active)
    {
        fprintf(stderr, "shadow size/display: wanted %d, got %d (row %d)\n", size, D3ModShadowSize(),
                sSetIndex(row, d3_mod_str(row.szName)));
        return 1;
    }
    const size_t extra = size == 4096 ? 536870912 : size == 2048 ? 134217728 : 0;
    if (D3ModGraphicsBudget() != 390070272 + extra) return 1;
    if (next == 3)
    {
        d3_mod_set("graphics", "Shadows");
        if (sSetIndex(row, d3_mod_str(row.szName)) != 1 ||
            sSetIndex(row, d3_mod_start_str(row.szName), true) != active ||
            D3ModShadowSize() != size) return 1;
    }
    else if (next >= 0)
    {
        char value[64], label[64];
        if (!sSetValue(row.szArg, next, value, label, sizeof value)) return 1;
        d3_mod_set(row.szName, value);  // What the Options selector writes.
        if (sSetIndex(row, d3_mod_str(row.szName)) != next ||
            sSetIndex(row, d3_mod_start_str(row.szName), true) != active ||
            D3ModShadowSize() != size) return 1;
    }
    d3_mods_clean_exit();
    return 0;
}

static bool Run(int size, int next = -1)
{
    // Settings pin their startup snapshot per process.
    const pid_t pid = fork();
    if (pid == 0) _exit(Check(size, next));
    int status;
    return pid > 0 && waitpid(pid, &status, 0) == pid && WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

static bool Seed(const char * contents)
{
    FILE * file = fopen((g_dir + "/mods.txt").c_str(), "w");
    if (!file) return false;
    const bool wrote = fputs(contents, file) >= 0;
    return fclose(file) == 0 && wrote;
}

int main()
{
    char dir[] = "/tmp/d3-shadow-size-XXXXXX";
    if (!mkdtemp(dir)) return 1;
    g_dir = dir;
    const bool ok = Run(1024, 1) && Run(2048, 2) && Run(4096, 0) && Run(1024) &&
        Seed("graphics = Shadows\n") && Run(2048, 0) && Run(1024) &&
        Seed("shadow_size = 2048\n") && Run(2048) &&
        Seed("shadow_size = -\n") && Run(1024, 3) && Run(2048);
    for (const char * file : {"mods.txt", "mods-lastgood.txt", "mods-starting.txt"})
        unlink((g_dir + "/" + file).c_str());
    rmdir(g_dir.c_str());
    if (!ok) fprintf(stderr, "Shadow detail test failed\n");
    return ok ? 0 : 1;
}
