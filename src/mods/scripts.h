// Mod scripts (src/mods/scripts.cpp, issue 73): what the F10 overlay's Scripts page
// (src/host/overlay_menu.cpp) asks about them. Any thread.
#pragma once

#include <string>
#include <vector>

namespace D3ModScripts {

struct Listed
{
    std::string sName, sDescription, sError;
    bool bRunning;
};

}  // namespace D3ModScripts

// The scripts folder (<save>/scripts) and the scripts found in it at the last look.
std::string D3ModScriptsFolder();
void D3ModScriptsList(std::vector<D3ModScripts::Listed> & listed);
