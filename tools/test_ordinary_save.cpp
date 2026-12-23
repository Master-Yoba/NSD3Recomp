// SPDX-License-Identifier: GPL-3.0-or-later
// Source-only subprocess fixture: real nn::fs calls and opaque synthetic save payloads.
#include "nn/fs/save_file.h"
#include "nn/nn_types.h"
#include <csignal>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <sys/resource.h>

namespace nn { namespace fs {
struct FileHandle { void * handle; };
Result MountSaveData(const char *, const account::Uid &);
Result CreateDirectory(const char *);
Result OpenFile(FileHandle *, const char *, int);
Result ReadFile(unsigned long *, FileHandle, long, void *, unsigned long);
void CloseFile(FileHandle);
Result Commit(const char *);
}}

extern "C" void d3_startup_keepalive() {}
extern "C" void d3_startup_add(int, double, long long) {}

constexpr const char * kAccount = "save0:/account.dat";
constexpr const char * kProfile = "save0:/profile.dat";
constexpr const char * kHero = "save0:/heroes/0000000000000001.dat";

bool Write(const char * path, const char * bytes)
{
    return d3_write_profile_save(path, bytes, static_cast<int>(strlen(bytes)));
}

int main(int argc, char ** argv)
{
    using namespace nn::fs;
    if (argc != 2 || MountSaveData("save0", nn::account::Uid{{1, 2}}).value)
        return 2;
    const char * mode = argv[1];
    if (!strcmp(mode, "seed"))
    {
        return CreateDirectory("save0:/heroes").value ||
               !Write(kAccount, "gold=100;stash=Amber") ||
               !Write(kProfile, "profile=original") ||
               !Write(kHero, "hero=old;inventory=Sword") ||
               Commit("save0").value;
    }
    if (!strcmp(mode, "success"))
    {
        return !Write(kAccount, "gold=50;stash=Sword") ||
               !Write(kProfile, "profile=new") ||
               !Write(kHero, "hero=new;inventory=Amber") ||
               Commit("save0").value;
    }
    if (!strcmp(mode, "reload"))
    {
        for (const char * path : {kAccount, kProfile, kHero})
        {
            FileHandle file;
            if (OpenFile(&file, path, 1).value)
                return 3;
            char bytes[128];
            unsigned long count = 0;
            const auto read = ReadFile(&count, file, 0, bytes, sizeof bytes);
            CloseFile(file);
            if (read.value || count == sizeof bytes)
                return 4;
            printf("%.*s\n", static_cast<int>(count), bytes);
        }
        return 0;
    }
    if (!strcmp(mode, "rename-error"))
        return Write("save0:/heroes", "not a directory") ? 5 : 0;

    const bool interrupted = !strcmp(mode, "interrupt");
    if (!interrupted && strcmp(mode, "write-error"))
        return 6;
    if (interrupted && !Write(kAccount, "gold=50;stash=Sword"))
        return 7;
    const struct rlimit limit{16, 16};
    const struct rlimit noCore{0, 0};
    if (setrlimit(RLIMIT_CORE, &noCore) || setrlimit(RLIMIT_FSIZE, &limit) ||
        signal(SIGXFSZ, interrupted ? SIG_DFL : SIG_IGN) == SIG_ERR)
        return 8;
    // More than 16 bytes: write part of the staged file before the next write hits the limit.
    const bool ok = Write(kHero, "hero=new;inventory=Amber;level=70");
    return (interrupted || ok) ? 9 : 0;
}
