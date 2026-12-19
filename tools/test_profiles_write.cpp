// SPDX-License-Identifier: GPL-3.0-or-later
// Local co-op's profiles.txt (src/nn/account/account.cpp) keeps its controllers when a new one
// cannot be saved. Made-up controller keys only; POSIX only.
#include "nn/account/account.cpp"

#include <signal.h>
#include <sys/resource.h>
#include <unistd.h>

#include <fstream>
#include <iterator>
#include <string>

static std::string g_folder;
static const char * g_key = "";
extern "C" const char * d3_save_dir(void) { return g_folder.c_str(); }
extern "C" const char * d3_mod_str(const char *) { return ""; }
extern "C" int d3_input_player_key(int player, char * out, int size)
{
    snprintf(out, static_cast<size_t>(size), "%s", player == 1 ? g_key : "");
    return out[0] != 0;
}

static std::string Saved()
{
    std::ifstream f(g_folder + "/profiles.txt", std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(f), {});
}

static int Join(const char * key)
{
    nn::account::UserSelectionSettings settings = {};
    settings.invalidUidList[0] = kLocalUser;
    nn::account::Uid user;
    g_key = key;
    D3AccountSigningIn(1);
    nn::account::ShowUserSelector(&user, settings);
    return ProfileOf(user);
}

int main()
{
    const char * temp = getenv("TMPDIR");
    g_folder = std::string(temp && *temp ? temp : "/tmp") + "/d3-profiles-XXXXXX";
    if (!mkdtemp(&g_folder[0]))
    {
        return 1;
    }
    bool ok = Join("pad-one") == 2;
    const std::string before = Saved();
    ok = before.find("\n2 pad-one -\n") != std::string::npos && ok;

    // No more than 16 bytes can be written to a file: a full drive.
    signal(SIGXFSZ, SIG_IGN);
    rlimit limit;
    getrlimit(RLIMIT_FSIZE, &limit);
    const rlim_t usual = limit.rlim_cur;
    limit.rlim_cur = 16;
    setrlimit(RLIMIT_FSIZE, &limit);
    ok = Join("pad-two") == 3 && ok;
    limit.rlim_cur = usual;
    setrlimit(RLIMIT_FSIZE, &limit);
    ok = Saved() == before && access((g_folder + "/profiles.txt.new").c_str(), F_OK) != 0 && ok;

    ok = Join("pad-three") == 4 && Saved().find("\n4 pad-three -\n") != std::string::npos && ok;
    unlink((g_folder + "/profiles.txt").c_str());
    unlink((g_folder + "/profiles.txt.new").c_str());
    rmdir(g_folder.c_str());
    if (!ok)
    {
        fprintf(stderr, "Co-op profiles test failed\n");
    }
    return ok ? 0 : 1;
}
