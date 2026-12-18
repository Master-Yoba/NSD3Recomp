// Synthetic Statistics overlay data, with no renderer or game objects. Compile this
// translation unit with Recomp src/ and the pinned ImGui include directory on the
// include path. Link with -Wl,-dead_strip (macOS) or -ffunction-sections
// -fdata-sections -Wl,--gc-sections (Linux) to discard the unused rendering code.
#include "../src/host/overlay_stats.cpp"

int main()
{
    const std::map<std::string, double> values = {
        {"skill_uses/active", 4}, {"skill_damage/active", 120},
        {"skill_damage/passive", 30}, {"skill_uses/utility", 2},
        {"skill_uses/explicit_zero", 0}, {"skill_damage/explicit_zero", 10},
    };
    const auto rows = Gather(values, "skill_uses/", "skill_damage/", false);
    if (rows.size() != 4) return 1;
    auto matches = [&](const char * name, bool hasCount, double count, double damage) {
        const auto it = std::find_if(rows.begin(), rows.end(),
            [&](const Entry & e) { return e.name == name; });
        return it != rows.end() && it->hasCount == hasCount && it->count == count && it->second == damage;
    };
    return matches("active", true, 4, 120) && matches("passive", false, 0, 30) &&
           matches("utility", true, 2, 0) && matches("explicit_zero", true, 0, 10) ? 0 : 1;
}
