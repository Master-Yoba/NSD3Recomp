// Statistics (src/mods/stats.cpp, issue 442): what the F10 overlay's Statistics page
// (src/host/overlay_stats.cpp) asks about them. Plain types, so the overlay needs no game
// headers. Any thread.
#pragma once

#include <stdint.h>

#include <map>
#include <string>
#include <vector>

namespace D3ModStats {

// One hero's counts. values holds every count by key (docs/mods/STATISTICS.md lists them):
// plain ones such as "kills" or "deaths", and lists whose key has a prefix and the game's
// internal name, such as "kill.rare/Skeleton_A" or "skill_damage/Barbarian_Bash".
struct Hero
{
    uint64_t id = 0;
    std::string name;
    int playerClass = 0;  // the game's PLAYER_CLASS_* (1 Barbarian ... 6 Necromancer, 0 Demon Hunter)
    int level = 0, paragon = 0;
    bool inGame = false;  // playing on this machine now
    std::map<std::string, double> values;
};

struct Snapshot
{
    unsigned generation = 0;  // changes whenever a count does
    std::vector<Hero> heroes; // most recently played first
    std::map<std::string, std::string> labels;  // internal name -> name in the game's language
    std::string file;         // where they are kept
};

}  // namespace D3ModStats

// A copy of every count. Returns false (and leaves the snapshot alone) when nothing changed
// since the generation it already holds.
bool D3ModStatsGet(D3ModStats::Snapshot & snapshot);
// Forgets every count (all heroes), at the server's next update.
void D3ModStatsReset();
