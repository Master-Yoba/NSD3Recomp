// SPDX-License-Identifier: GPL-3.0-or-later
// The Vulkan renderer's list of saved pipelines (src/gfx/vulkan/record_list.h) keeps growing in
// step after a write was cut short, after a layout change, and when the file goes missing.
// Made-up records only; POSIX only.
#include "gfx/vulkan/record_list.h"

#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>

namespace {

typedef std::vector<std::string> Records;

Records Load(const std::string & path, uint32_t version = 1)
{
    return RecordList(7, version, 8).Read(path);
}

long Size(const std::string & path)
{
    FILE * f = fopen(path.c_str(), "rb");
    if (!f)
    {
        return -1;
    }
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fclose(f);
    return size;
}

int g_failures;
void Check(bool ok, const char * what)
{
    if (!ok)
    {
        fprintf(stderr, "FAIL %s\n", what);
        g_failures++;
    }
}

}  // namespace

int main()
{
    const char * temp = getenv("TMPDIR");
    std::string folder = std::string(temp && *temp ? temp : "/tmp") + "/d3-records-XXXXXX";
    if (!mkdtemp(&folder[0]))
    {
        return 1;
    }
    const std::string path = folder + "/pipelines.bin", a = "aaaaaaaa", b = "bbbbbbbb", c = "cccccccc", d = "dddddddd";
    {
        RecordList list(7, 1, 8);
        Check(list.Read(path).empty(), "no file yet");
        Check(list.Add(path, {a, a}), "the first record");
        Check(!list.Add(path, {a}), "a record it has");
        Check(list.Add(path, {b}), "a second record");
    }
    Check(Load(path) == Records({a, b}) && Size(path) == 12 + 16, "both kept, once each");

    // The last record cut short: what is whole stays, and new ones are in step.
    Check(truncate(path.c_str(), 12 + 16 - 3) == 0, "cutting the file");
    {
        RecordList list(7, 1, 8);
        Check(list.Read(path) == Records({a}), "the whole records of a cut file");
        Check(list.Add(path, {c}) && list.Add(path, {d}), "adding to a cut file");
    }
    Check(Load(path) == Records({a, c, d}) && Size(path) == 12 + 24, "a cut file is whole again");

    // Another layout's file is replaced, not added to.
    {
        RecordList list(7, 2, 8);
        Check(list.Read(path).empty(), "another layout's records are not read");
        Check(list.Add(path, {b}), "adding to another layout's file");
    }
    Check(Load(path, 2) == Records({b}), "the new layout's record is kept");

    // Deleted while the game runs (a cleared cache): written again with everything known.
    {
        RecordList list(7, 2, 8);
        list.Read(path);
        unlink(path.c_str());
        Check(list.Add(path, {c}), "adding after the file was deleted");
    }
    Check(Load(path, 2) == Records({b, c}), "a deleted file comes back whole");

    // A save that fails (here its folder is missing) is tried again without new records.
    {
        const std::string sub = folder + "/later", late = sub + "/pipelines.bin";
        RecordList list(7, 2, 8);
        list.Read(late);
        Check(!list.Add(late, {a}), "a save that cannot work");
        mkdir(sub.c_str(), 0700);
        Check(list.Add(late, {}), "the save tried again");
        Check(!list.Add(late, {}), "nothing left to save");
        Check(Load(late, 2) == Records({a}), "the record saved late");
        unlink(late.c_str());
        rmdir(sub.c_str());
    }

    unlink(path.c_str());
    Check(access((path + ".tmp").c_str(), F_OK) != 0, "no temporary file left");
    rmdir(folder.c_str());
    return g_failures != 0;
}
