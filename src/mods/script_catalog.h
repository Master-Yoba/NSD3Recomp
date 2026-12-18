// Read only file names and the first comment; never start a Lua state from the UI.
#pragma once

#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#include <algorithm>
#include <string>
#include <vector>

namespace D3ScriptCatalog {

inline std::string Description(const std::string & sText)
{
    // The first line, when it is a comment ("-- Gold for every kill").
    if (sText.compare(0, 2, "--") != 0)
    {
        return "";
    }
    size_t nStart = 2;
    while (nStart < sText.size() && (sText[nStart] == '-' || sText[nStart] == ' '))
    {
        nStart++;
    }
    const size_t nEnd = sText.find_first_of("\r\n", nStart);
    return sText.substr(nStart, nEnd == std::string::npos ? std::string::npos : nEnd - nStart);
}


inline std::string ReadDescription(const std::string & sPath)
{
    std::string sHead;
    if (FILE * f = fopen(sPath.c_str(), "rb"))
    {
        char buf[512];
        const size_t n = fread(buf, 1, sizeof buf, f);
        sHead.assign(buf, n);
        fclose(f);
    }
    if (sHead.size() >= 3 && memcmp(sHead.data(), "\xEF\xBB\xBF", 3) == 0)
    {
        sHead.erase(0, 3);
    }
    return Description(sHead);
}

inline std::vector<std::string> Names(const std::string & sFolder)
{
    std::vector<std::string> names;
    if (DIR * dir = opendir(sFolder.c_str()))
    {
        while (dirent * e = readdir(dir))
        {
            const std::string s = e->d_name;
            if (s.size() > 4 && s.compare(s.size() - 4, 4, ".lua") == 0 && s[0] != '.')
            {
                struct stat tInfo;
                if (stat((sFolder + "/" + s).c_str(), &tInfo) == 0 && S_ISREG(tInfo.st_mode))
                {
                    names.push_back(s);
                }
            }
        }
        closedir(dir);
    }
    std::sort(names.begin(), names.end());
    return names;
}

}  // namespace D3ScriptCatalog
