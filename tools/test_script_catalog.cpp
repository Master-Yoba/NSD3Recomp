// Exercises exactly the Scripts menu catalog before any game/server update. Link the
// Recomp scripts.cpp object with function sections and dead stripping; no Lua/game
// objects are needed. On macOS: -Wl,-dead_strip; Linux: -Wl,--gc-sections.
#include "mods/scripts.h"

#include <stdlib.h>
#include <unistd.h>

#include <filesystem>
#include <fstream>
#include <iterator>

namespace fs = std::filesystem;
static std::string save;
extern "C" const char * d3_save_dir() { return save.c_str(); }

static std::string ReadText(const fs::path & path)
{
    std::ifstream f(path);
    return std::string(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
}

int main()
{
    char dir[] = "/tmp/d3-script-catalog-XXXXXX";
    if (!mkdtemp(dir)) return 1;
    save = dir;
    const fs::path scripts = fs::path(dir) / "scripts";
    std::vector<D3ModScripts::Listed> listed;
    D3ModScriptsList(listed);
    bool ok = listed.empty() && fs::is_regular_file(scripts / "README.txt") &&
              fs::is_directory(scripts / "examples");
    std::ofstream(scripts / "README.txt") << "player's README\n";
    std::ofstream(scripts / "B.lua") << "\xEF\xBB\xBF-- Second\nerror('not run by the catalog')\n";
    std::ofstream(scripts / "A.lua") << "-- First\nerror('not run by the catalog')\n";
    std::ofstream(scripts / ".hidden.lua") << "-- Not shown\n";
    std::ofstream(scripts / "notes.txt") << "-- Not a script\n";
    fs::create_directory(scripts / "folder.lua");
    D3ModScriptsList(listed);
    ok = ok && ReadText(scripts / "README.txt") == "player's README\n" && listed.size() == 2 &&
         listed[0].sName == "A.lua" && listed[0].sDescription == "First" &&
         listed[1].sName == "B.lua" && listed[1].sDescription == "Second" &&
         !listed[0].bRunning && !listed[1].bRunning;
    fs::remove(scripts / "A.lua");
    std::ofstream(scripts / "B.lua") << "-- Changed description\n";
    D3ModScriptsList(listed);
    ok = ok && listed.size() == 1 && listed[0].sName == "B.lua" &&
         listed[0].sDescription == "Changed description" && !listed[0].bRunning;
    fs::remove_all(dir);
    return ok ? 0 : 1;
}
