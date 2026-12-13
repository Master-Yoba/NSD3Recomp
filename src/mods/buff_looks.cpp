// Hide buff transformations (setting hide_buff_looks, issue #360): the big class buffs keep
// the hero's own look (and transmog) instead of changing it.
//
// Wrath of the Berserker, Akarat's Champion, Vengeance, Epiphany and Archon each add a "look
// switch" to the hero while they last: their power scripts call PowerBuffAddLookSwitch with a
// look's name, the server sends its hash to every client (SMSG_ACTOR_LOOK_OVERRIDE_CHANGED, or
// the look list when an actor comes into view), and the client's RActorAddLookOverride adds
// it to the actor, which then draws that look of its Appearance and drops its gear's look.
// With the setting on, that function (patched in cmake/DecompSources.cmake) asks
// D3ModHideBuffLook first and, for one of these looks on a hero, doesn't add it, so the hero
// keeps drawing its normal look. Removing a look that was never added does nothing, so the
// buff ending is unchanged. The buff itself (its damage, its effects around the hero, its
// skill changes) is not touched, nor is any other look switch (a dead hero's ghost, for one).
//
// It is the client's view: each player chooses for themselves how every hero looks to them.
// A change shows from the next time a buff starts.
#include <stdint.h>
#include <stdio.h>

extern "C" void d3_log_later(const char * format, ...);
extern "C" int d3_mod_on(const char * name);

namespace {

// The game's StringHashI (X/Sigma/TypeDescriptor/SymbolicValue.cpp): the hash the look names
// are sent as.
uint32_t sHash(const char * sz)
{
    uint32_t n = 0;
    for (; *sz; sz++)
    {
        char c = *sz;
        if (c >= 'A' && c <= 'Z')
        {
            c += 'a' - 'A';
        }
        n = n * 33 + (uint32_t)c;
    }
    return n;
}

// The looks the class buffs switch to, by name, as their power scripts name them (the same on
// the PS4 and Switch data). A rune picks one of a power's looks; the last of each group is the
// look without a rune. Every other look switch a power puts on a hero (Spirit Walk, Diamond
// Skin, Mirror Image, Serenity, Iron Skin, Steed Charge, Smoke Screen, Bone Armor, Blood Rush,
// Land of the Dead, Simulacrum ...) has a name of its own and is left alone.
const char * const kBuffLooks[] = {
    // Barbarian_WrathOfTheBerserker, and X1_Crusader_AkaratsChampion with no rune.
    "wrath",
    // X1_Crusader_AkaratsChampion's runes.
    "wrath_fire",
    "wrath_cower",
    "wrath_respawn",
    "wrath_cooldown",
    "wrath_charm",
    // X1_DemonHunter_Vengeance.
    "VengeanceA",
    "VengeanceB",
    "VengeanceC",
    "VengeanceD",
    "VengeanceE",
    "Vengeance",
    // X1_Monk_Epiphany.
    "EpiphanySand",
    "EpiphanyWater",
    "EpiphanyWind",
    "EpiphanyFire",
    "EpiphanyLightning",
    "Epiphany",
    // Wizard_Archon (every rune).
    "Archon",
};

bool sIsBuffLook(uint32_t nHash)
{
    static uint32_t s_aHashes[sizeof(kBuffLooks) / sizeof(kBuffLooks[0])];
    static bool s_bMade = false;
    if (!s_bMade)
    {
        for (size_t i = 0; i < sizeof(kBuffLooks) / sizeof(kBuffLooks[0]); i++)
        {
            s_aHashes[i] = sHash(kBuffLooks[i]);
        }
        s_bMade = true;
    }
    for (uint32_t n : s_aHashes)
    {
        if (n == nHash)
        {
            return true;
        }
    }
    return false;
}

}  // namespace

// From RActorAddLookOverride: 1 when the look switch <nLookHash> on an actor (a hero when
// <bPlayer>) is one of the class buffs' and the setting is on, so it isn't added.
int D3ModHideBuffLook(unsigned int nLookHash, int bPlayer)
{
    if (!bPlayer)
    {
        return 0;
    }
    const bool bHide = sIsBuffLook(nLookHash) && d3_mod_on("hide_buff_looks");
    // Each hero look switch once a run, for reports, with the Frame Pacing Log on.
    if (!d3_mod_on("frame_log"))
    {
        return bHide ? 1 : 0;
    }
    static uint32_t s_aSeen[32];
    static int s_nSeen = 0;
    bool bSeen = false;
    for (int i = 0; i < s_nSeen; i++)
    {
        bSeen = bSeen || s_aSeen[i] == nLookHash;
    }
    if (!bSeen && s_nSeen < 32)
    {
        s_aSeen[s_nSeen++] = nLookHash;
        d3_log_later("buff looks: hero look switch %08x%s\n", nLookHash, bHide ? " hidden" : "");
    }
    return bHide ? 1 : 0;
}
