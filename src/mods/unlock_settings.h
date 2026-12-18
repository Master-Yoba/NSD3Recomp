// Which unlock grants should run on a join or a change to an unlock setting.
#pragma once

namespace D3UnlockSettings {

enum Grant
{
    Amiibo = 1 << 0,
    Cosmetics = 1 << 1,
    Transmogs = 1 << 2,
    StashTabs = 1 << 3,
};

struct Settings
{
    bool amiibo, cosmetics, transmogs;
    int stashTabs;
};

inline int StashTabCount(int tabs)
{
    return tabs < 0 ? 0 : tabs > 100 ? 100 : tabs;  // Same 100-tab limit as the stash grid.
}

inline unsigned OnJoin(const Settings & current)
{
    return (current.amiibo ? Amiibo : 0) |
           (current.cosmetics ? Cosmetics : 0) |
           (current.transmogs ? Transmogs : 0) |
           (current.stashTabs > 0 ? StashTabs : 0);
}

struct ActiveSettings
{
    // Do not consume a change before there is a player to receive it. Joining a game
    // separately applies every enabled grant, regardless of what the previous game used.
    unsigned Update(const Settings & current, bool hasPlayers)
    {
        if (!hasPlayers)
        {
            return 0;
        }
        const unsigned grants = OnJoin(current);
        const unsigned changed = (current.amiibo != previous.amiibo ? Amiibo : 0) |
                                 (current.cosmetics != previous.cosmetics ? Cosmetics : 0) |
                                 (current.transmogs != previous.transmogs ? Transmogs : 0) |
                                 (current.stashTabs != previous.stashTabs ? StashTabs : 0);
        previous = current;
        return grants & changed;
    }

private:
    Settings previous{};
};

}  // namespace D3UnlockSettings
