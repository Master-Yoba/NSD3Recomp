// mods.txt as the game reads and saves it (src/host/mod_settings.cpp): a setting changed in the
// game keeps every other one in the file, whatever else touched the file meanwhile.
// Run by tools/run_mod_cpp_fixtures.sh in a folder of its own, given as the argument.
#include "compat/d3_mod_settings.h"

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <unistd.h>

#include <string>

static std::string g_dir;
extern "C" const char * d3_save_dir(void) { return g_dir.c_str(); }

static int g_failed;
static void Check(bool ok, const char * what)
{
    if (!ok)
    {
        printf("  FAILED: %s\n", what);
        g_failed = 1;
    }
}

static std::string Read(const std::string & path)
{
    std::string text;
    if (FILE * f = fopen(path.c_str(), "rb"))
    {
        char buffer[4096];
        size_t n;
        while ((n = fread(buffer, 1, sizeof buffer, f)) > 0)
        {
            text.append(buffer, n);
        }
        fclose(f);
    }
    return text;
}

static void Write(const std::string & path, const std::string & text)
{
    FILE * f = fopen(path.c_str(), "wb");
    if (!f || fwrite(text.data(), 1, text.size(), f) != text.size() || fclose(f) != 0)
    {
        perror(path.c_str());
        exit(2);
    }
}

static bool Has(const std::string & text, const std::string & line) { return text.find(line + "\n") != std::string::npos; }

extern "C" void d3_mods_started_ok(void);

// A start of the game (in a process of its own) after one that never got to the title screen.
// `good` is mods-lastgood.txt, or null for none; `closed` makes it one that cannot be read.
static void Start(const std::string & dir, const char * good, bool closed, const std::string & want, const std::string & wantGood)
{
    fflush(stdout);
    const pid_t child = fork();
    if (child == 0)
    {
        g_failed = 0;
        g_dir = dir;
        mkdir(dir.c_str(), 0755);
        const std::string mods = dir + "/mods.txt", lastGood = dir + "/mods-lastgood.txt";
        Write(mods, "alpha = 1\n");
        Write(dir + "/mods-starting.txt", "x\n");
        if (good)
        {
            Write(lastGood, good);
            chmod(lastGood.c_str(), closed ? 0 : 0644);
        }
        if (!closed || access(lastGood.c_str(), R_OK) != 0)
        {
            d3_mod_str("alpha");
            chmod(lastGood.c_str(), 0644);
            Check(Read(mods) == want, (dir + ": mods.txt after the failed start").c_str());
            Check(Read(lastGood) == (good ? good : ""), (dir + ": the last good settings are left alone").c_str());
            d3_mods_started_ok();
            Check(Read(lastGood) == wantGood, (dir + ": what is kept as the last good settings").c_str());
        }
        fflush(stdout);
        _exit(g_failed);
    }
    int status = 1;
    waitpid(child, &status, 0);
    g_failed |= status != 0;
}

int main(int argc, char ** argv)
{
    if (argc != 2)
    {
        return 2;
    }
    g_dir = argv[1];
    Start(g_dir + "/restored", "beta = 2\n", false, "beta = 2\n", "beta = 2\n");
    Start(g_dir + "/defaults", nullptr, false, "", "");
    Start(g_dir + "/closed", "beta = 2\n", true, "alpha = 1\n", "alpha = 1\n");
    const std::string file = g_dir + "/mods.txt";
    std::string list = "first.lua";
    for (int i = 0; i < 300; i++)
    {
        list += ",script" + std::to_string(i) + ".lua";
    }
    Write(file, "# comment\nalpha = 1\nscripts_on = " + list + "\r\nbeta 2\nlast = 3");

    Check(d3_mod_str("scripts_on") == list, "a long value is read whole");
    Check(d3_mod_int("alpha", 0) == 1 && d3_mod_int("beta", 0) == 2 && d3_mod_int("last", 0) == 3, "both spellings are read");
    d3_mod_set("gamma", "4");
    Check(Has(Read(file), "scripts_on = " + list), "a long value is saved whole");

    // RecompLauncher saves the file, and a setting is changed in the game right after.
    Write(file, Read(file) + "launcher = 5\n");
    d3_mod_set("alpha", "6");
    Check(Has(Read(file), "launcher = 5") && Has(Read(file), "alpha = 6"), "a change from outside is kept");
    Check(d3_mod_int("launcher", 0) == 5, "and used");

    // The same, of the same length and with the same time (Windows keeps whole seconds).
    struct stat st;
    stat(file.c_str(), &st);
    std::string same = Read(file);
    same.replace(same.find("launcher = 5"), 12, "launcher = 9");
    Write(file, same);
#ifdef __APPLE__
    const struct timespec times[2] = {st.st_atimespec, st.st_mtimespec};
#else
    const struct timespec times[2] = {st.st_atim, st.st_mtim};
#endif
    utimensat(AT_FDCWD, file.c_str(), times, 0);
    d3_mod_set("beta", "7");
    Check(Has(Read(file), "launcher = 9") && Has(Read(file), "beta = 7"), "a change that the file's time does not show is kept");

    // The file is there but cannot be opened (another program has it, on Windows).
    const std::string before = Read(file);
    Write(file, before + "outside = 7\n");
    chmod(file.c_str(), 0);
    if (access(file.c_str(), R_OK) != 0)       // (root can read it all the same)
    {
        d3_mod_set("delta", "8");
        Check(d3_mod_int("alpha", 0) == 6, "the settings in use stay when the file cannot be read");
        chmod(file.c_str(), 0644);
        Check(Read(file) == before + "outside = 7\n", "a file that cannot be read is not saved over");
        d3_mod_set("delta", "9");
        Check(Has(Read(file), "outside = 7") && Has(Read(file), "alpha = 6") && Has(Read(file), "delta = 9"),
              "and the next change is saved with the rest");
    }
    chmod(file.c_str(), 0644);

    remove(file.c_str());
    d3_mod_set("epsilon", "10");
    Check(Has(Read(file), "epsilon = 10") && !Has(Read(file), "alpha = 6"), "a deleted file starts again from the build's values");
    puts(g_failed ? "FAILED" : "OK");
    return g_failed;
}
