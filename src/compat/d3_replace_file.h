// Moves a finished temporary file over the one it replaces, in one step, so the old file is
// never gone before the new one is there (a crash, a full disk or a failed rename keeps it).
// C's rename() does that on macOS, Linux and Android; on Windows it refuses to replace a file,
// so MoveFileEx does it there (src/libc/posix_win32.c).
#pragma once

#include <stdio.h>

#ifdef _WIN32
#ifdef __cplusplus
extern "C"
#endif
    int
    d3_replace_file_win32(const char * szTemp, const char * szFile);
#endif

// True when szFile now holds what szTemp held.
static inline bool d3_replace_file(const char * szTemp, const char * szFile)
{
#ifdef _WIN32
    return d3_replace_file_win32(szTemp, szFile) != 0;
#else
    return rename(szTemp, szFile) == 0;
#endif
}
