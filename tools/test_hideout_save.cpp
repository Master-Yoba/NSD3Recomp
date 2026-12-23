// Tests the hideout editor's draft, zone and layout writer, using only synthetic text:
//   c++ -std=c++17 -I src tools/test_hideout_save.cpp -o /tmp/d3-test-hideout && /tmp/d3-test-hideout
#include "mods/hideout_save.h"

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <filesystem>
#include <iterator>

namespace fs = std::filesystem;

static std::string ReadText(const fs::path & tPath)
{
    std::ifstream f(tPath, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
}

int main()
{
    char szDir[] = "/tmp/d3-hideout-save-XXXXXX";
    if (!mkdtemp(szDir))
    {
        perror("mkdtemp");
        return 1;
    }
    const fs::path tRoot(szDir);
    const fs::path tFile = tRoot / "layout.txt";
    const fs::path tTemp = tRoot / "layout.txt.new";
    const std::string sOld = "title First layout\n";
    const std::string sNew = "title Revised layout\n";

    bool bOk = D3HideoutSave::WriteText(tFile.string(), sOld) && ReadText(tFile) == sOld;
    // The temp file was not committed (e.g. interrupted before rename). Attempting
    // commit with no temp file must fail without removing the existing layout.
    bOk = bOk && !D3HideoutSave::ReplaceText(tTemp.string(), tFile.string()) && ReadText(tFile) == sOld;
    // Cannot open a directory as the staging output. Keep the old contents.
    bOk = bOk && fs::create_directory(tTemp) && !D3HideoutSave::WriteText(tFile.string(), sNew) &&
          ReadText(tFile) == sOld && fs::remove(tTemp);
    // A successful later attempt must replace the previous file and leave no temp.
    bOk = bOk && D3HideoutSave::WriteText(tFile.string(), sNew) && ReadText(tFile) == sNew && !fs::exists(tTemp);
    // A layout with a mistake in it is copied before it is written over.
    const fs::path tCopy = tRoot / "layout-before.txt";
    std::string sText;
    bOk = bOk && D3HideoutSave::KeepCopy(tFile.string(), tCopy.string()) && ReadText(tCopy) == sNew && ReadText(tFile) == sNew;
    // With no layout there is nothing to keep, and an older copy stays.
    bOk = bOk && D3HideoutSave::KeepCopy((tRoot / "none.txt").string(), tCopy.string()) && ReadText(tCopy) == sNew;
    // A layout that cannot be read, or a copy that cannot be written, is an error.
    const fs::path tFolder = tRoot / "folder";
    bOk = bOk && fs::create_directory(tFolder) && !D3HideoutSave::ReadText(tFolder.string(), sText) &&
          !D3HideoutSave::KeepCopy(tFolder.string(), tCopy.string()) && !D3HideoutSave::KeepCopy(tFile.string(), tFolder.string()) &&
          ReadText(tCopy) == sNew;
    fs::remove_all(tRoot);
    if (!bOk)
    {
        fprintf(stderr, "Hideout save replacement test failed\n");
        return 1;
    }
    return 0;
}
