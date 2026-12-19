// The hideout editor's draft, zone and layout text files.
#pragma once

#include <errno.h>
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

// False when the file is not there or cannot be read. errno says which.
inline bool ReadText(const std::string & sFile, std::string & sText)
{
    sText.clear();
    FILE * f = fopen(sFile.c_str(), "rb");
    if (!f)
    {
        return false;
    }
    char sz[4096];
    for (size_t n; (n = fread(sz, 1, sizeof sz, f)) > 0;)
    {
        sText.append(sz, n);
    }
    const bool bOk = !ferror(f);
    const int nError = errno;
    fclose(f);
    errno = bOk ? 0 : nError;
    return bOk;
}

// Copies a file that is about to be written over. True also when there is none.
inline bool KeepCopy(const std::string & sFile, const std::string & sCopy)
{
    std::string sText;
    if (!ReadText(sFile, sText))
    {
        return errno == ENOENT;
    }
    return WriteText(sCopy, sText);
}

}  // namespace D3HideoutSave
