// Synthetic validation of unlock dispatch, without a game or player save:
//   c++ -std=c++11 -I src tools/test_unlock_settings.cpp -o /tmp/d3-test-unlocks && /tmp/d3-test-unlocks
#include "mods/unlock_settings.h"

#include <stdio.h>

using namespace D3UnlockSettings;

#define CHECK(expr) do { if (!(expr)) { fprintf(stderr, "failed: %s\n", #expr); return 1; } } while (0)

int main()
{
    ActiveSettings active;
    Settings settings{};
    CHECK(OnJoin(settings) == 0);
    CHECK(active.Update(settings, true) == 0);

    settings.amiibo = true;
    CHECK(active.Update(settings, false) == 0);  // no player yet: change is not consumed
    CHECK(OnJoin(settings) == Amiibo);
    CHECK(active.Update(settings, true) == Amiibo);
    CHECK(active.Update(settings, true) == 0);  // unrelated setting change

    settings.cosmetics = true;
    settings.transmogs = true;
    CHECK(active.Update(settings, true) == (Cosmetics | Transmogs));
    CHECK(active.Update(settings, true) == 0);
    settings.stashTabs = StashTabCount(103);
    CHECK(settings.stashTabs == 100);
    CHECK(active.Update(settings, true) == StashTabs);
    settings.stashTabs = StashTabCount(104);  // same effective limit
    CHECK(active.Update(settings, true) == 0);
    CHECK(OnJoin(settings) == (Amiibo | Cosmetics | Transmogs | StashTabs));

    settings.amiibo = false;
    CHECK(active.Update(settings, true) == 0);  // turning it off neither grants nor revokes
    settings.stashTabs = StashTabCount(-1);
    CHECK(settings.stashTabs == 0);
    CHECK(active.Update(settings, true) == 0);
    CHECK(OnJoin(settings) == (Cosmetics | Transmogs));
    settings.amiibo = true;
    CHECK(active.Update(settings, false) == 0);
    CHECK(active.Update(settings, true) == Amiibo);

    return 0;
}
