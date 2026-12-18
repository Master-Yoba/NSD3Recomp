// The hideout editor's draft, zone and layout text files.
#pragma once

#include <stdio.h>

#include <fstream>
#include <string>

#ifdef _WIN32
extern "C" int d3_replace_file_win32(const char * szTemp, const char * szFile);
#endif

namespace D3HideoutSave {

inline bool ReplaceText(const std::string & sTemp, const std::string & sFile)
{
    // Do not unlink the last good copy first: a failed rename or interrupted game
    // must leave it readable. The staging file sits beside the destination.
#ifdef _WIN32
    return d3_replace_file_win32(sTemp.c_str(), sFile.c_str()) != 0;
#else
    return rename(sTemp.c_str(), sFile.c_str()) == 0;
#endif
}

inline bool WriteText(const std::string & sFile, const std::string & sText)
{
    const std::string sTemp = sFile + ".new";
    std::ofstream f(sTemp, std::ios::binary | std::ios::trunc);
    f << sText;
    f.close();
    return f && ReplaceText(sTemp, sFile);
}

}  // namespace D3HideoutSave
