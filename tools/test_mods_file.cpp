// mods.txt as the game reads and saves it (src/host/mod_settings.cpp): a setting changed in the
// game keeps every other one in the file, whatever else touched the file meanwhile.
// Run by tools/run_mod_cpp_fixtures.sh in a folder of its own, given as the argument.
#include "compat/d3_mod_settings.h"

#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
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

int main(int argc, char ** argv)
{
    if (argc != 2)
    {
        return 2;
    }
    g_dir = argv[1];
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
