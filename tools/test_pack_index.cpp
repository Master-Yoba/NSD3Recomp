// A damaged data.d3pack must fall back to the folder's files, not stop the game. Synthetic archives only.
#include "host/pack.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#include <filesystem>
#include <fstream>
#include <string>

namespace fs = std::filesystem;

static std::string Little(uint64_t v, int n)
{
    std::string s;
    for (int i = 0; i < n; i++)
    {
        s += static_cast<char>(v >> (8 * i));
    }
    return s;
}

// One 4-byte file, "a.txt", with whatever the header and its record are told to say.
static long long Files(const fs::path & folder, uint64_t indexOffset, uint64_t indexSize, uint32_t count,
                       uint64_t offset, uint64_t size)
{
    fs::create_directory(folder);
    std::ofstream(folder / "data.d3pack", std::ios::binary)
        << std::string("D3PACK1\0", 8) << Little(indexOffset, 8) << Little(indexSize, 8) << Little(count, 4)
        << Little(0, 4) << "data" << std::string(12, '\0') << Little(offset, 8) << Little(size, 8) << Little(5, 2)
        << "a.txt";
    return d3_pack_add_folder(folder.string().c_str());
}

int main()
{
    std::string name = (fs::temp_directory_path() / "d3-pack-XXXXXX").string();
    if (!mkdtemp(&name[0]))
    {
        return 1;
    }
    const fs::path root(name);
    const uint64_t huge = 0x7fffffffffffffffull;
    bool ok = Files(root / "good", 48, 23, 1, 32, 4) == 1;
    ok = Files(root / "huge", 48, huge, 1, 32, 4) == 0 && ok;
    ok = Files(root / "negative", 48, ~0ull, 1, 32, 4) == 0 && ok;
    ok = Files(root / "past-end", huge, 23, 1, 32, 4) == 0 && ok;
    ok = Files(root / "count", 48, 23, 0xffffffffu, 32, 4) == 0 && ok;
    ok = Files(root / "entry", 48, 23, 1, huge, huge) == 0 && ok;
    int fd;
    long long offset, size;
    char data[4];
    ok = d3_pack_find((root / "good" / "A.TXT").string().c_str(), &fd, &offset, &size) && size == 4 &&
         d3_pack_read(fd, offset, size, 0, data, sizeof data) == 4 && std::string(data, 4) == "data" && ok;
    fs::remove_all(root);
    if (!ok)
    {
        fprintf(stderr, "Damaged pack index test failed\n");
    }
    return ok ? 0 : 1;
}
