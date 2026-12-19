// SPDX-License-Identifier: GPL-3.0-or-later
// Reading ahead (src/nn/fs/fs.cpp) with synthetic files: one let go of while it waits in the
// queue and asked for again is read once, so the memory allowed for reading ahead is all free
// again afterwards and later files are still read.
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>

extern "C" {
void d3_startup_keepalive() {}
void d3_startup_add(int, double, long long) {}
void d3_fs_mount(const char *, const char *);
void d3_fs_preload(const char *);
int d3_fs_preloaded(const char *);
void d3_fs_preload_wait(const char *);
void d3_fs_preload_drop(const char *);
}

static bool Read(const char * path)
{
    for (int i = 0; i < 300; i++)
    {
        if (d3_fs_preloaded(path) == 1)
        {
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return false;
}

int main()
{
    setenv("D3_READ_AHEAD_MB", "1", 1);
    std::string name = (std::filesystem::temp_directory_path() / "d3-ahead-XXXXXX").string();
    if (!mkdtemp(&name[0]))
    {
        return 1;
    }
    for (const char * file : {"a", "b", "c"})
    {
        std::ofstream(std::filesystem::path(name) / file, std::ios::binary) << std::string(2 << 20, 'x');
    }
    d3_fs_mount("t", name.c_str());
    d3_fs_preload("t:/a");
    bool ok = Read("t:/a");             // more than is allowed at once: b waits in the queue
    d3_fs_preload("t:/b");
    d3_fs_preload_wait("t:/b");         // not begun: let go of
    d3_fs_preload_drop("t:/b");
    d3_fs_preload("t:/b");              // asked for again
    d3_fs_preload_drop("t:/a");
    ok = Read("t:/b") && ok;
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    d3_fs_preload_drop("t:/b");
    d3_fs_preload("t:/c");
    ok = Read("t:/c") && ok;
    std::filesystem::remove_all(name);
    if (!ok)
    {
        fprintf(stderr, "Read-ahead test failed\n");
    }
    fflush(stderr);
    _exit(ok ? 0 : 1);                  // the reading threads never end
}
