// Convert a hero between seasonal and non-seasonal (issue #463; setting season_convert).
//
// Included into the patched X/Client/UserInterface/Console/UIConsoleMainMenu.cpp, just before its
// OnUpdate, which calls D3ModSeasonConvertUpdate each frame the main menu is up
// (cmake/DecompSources.cmake).
//
// Whether a hero is seasonal is one number in its save: the season it was made in
// (digest season_created). It counts as seasonal while that is the season now running
// (UIOnlineActions::IsActiveSeason). So converting changes that number and nothing else: the
// hero keeps its level, gear, skills and progress. Paragon, the stash, gold, blood shards and
// the crafters belong to each side of the account (its partitions), so a converted hero sees
// the other side's. The exception is Kanai's Cube: the powers extracted on the hero's old side
// are added to its new side, and the cube is unlocked there if it was on the old side
// (src/mods/season_convert.cpp), so the cube doesn't look wiped.
//
// The setting is a request, "seasonal" or "nonseasonal", acted on for the hero shown on the
// main menu (player one's loaded hero) and then cleared. In a game the save must keep matching
// the game's own seasonal flag (CHero::Validate), so a request chosen from the pause menu waits
// until the player is back on the main menu.
#include <stdio.h>
#include <string.h>

extern "C" __attribute__((weak)) void d3_overlay_toast(const char * szText, float flSeconds);  // src/host/overlay.cpp
namespace Console { namespace GamerProfile {
BOOL IsAccountLoaded(int32 nUserIdx);                                                // GamerProfileNX64.cpp
void SetHero(int32 nUserIdx, const D3::Hero::SavedDefinition & tSavedDefinition);    // GamerProfileNX64.cpp
} }
namespace Console { namespace UIOnlineActions {
void SetGameParamsForHero(const D3::Account::SavedDefinition & tAccount, const D3::Hero::SavedDefinition & tHero, Online::GameParams & tParams);  // OnlineActions.cpp
} }
namespace UIMainMenu { namespace Console { void sCheckForSeasonalHero(int32 nControllerIndex); } }  // below, in UIConsoleMainMenu.cpp
int D3ModSeasonConvertCarryCube(D3::Account::SavedDefinition & tAccount, bool bHardcore, bool bSolo, bool bToSeasonal, bool * pbUnlocked);  // src/mods/season_convert.cpp

// What the cube carry did, for the message: "", ", Kanai's Cube unlocked", ", 3 Kanai's Cube powers
// carried over" or ", Kanai's Cube unlocked, 3 powers carried over" (kept short: it shows over the logo).
static void sD3ModSeasonConvertCubeText(char * szOut, size_t nOut, int nAdded, bool bUnlocked)
{
    szOut[0] = 0;
    if (bUnlocked)
    {
        snprintf(szOut, nOut, ", Kanai's Cube unlocked");
    }
    if (nAdded > 0)
    {
        const size_t nUsed = strlen(szOut);
        snprintf(szOut + nUsed, nOut - nUsed, bUnlocked ? ", %d power%s carried over" : ", %d Kanai's Cube power%s carried over",
                 nAdded, nAdded == 1 ? "" : "s");
    }
}

static void sD3ModSeasonConvertSay(const char * szText)
{
    fprintf(stderr, "season convert: %s\n", szText);
    if (d3_overlay_toast)
    {
        d3_overlay_toast(szText, 6.0f);
    }
}

void D3ModSeasonConvertUpdate()
{
    const char * szTo = d3_mod_str("season_convert");
    const bool bToSeasonal = strcmp(szTo, "seasonal") == 0;
    if (!bToSeasonal && strcmp(szTo, "nonseasonal") != 0)
    {
        return;
    }
    if (::Console::Screens::IsModalDialogVisible() || ::Console::Screens::IsScreenTransitioning())
    {
        return;
    }
    const int32 nUser = ::Console::GamerProfile::GetPrimaryProfileUserIndex();
    if (nUser < 0 || !::Console::GamerProfile::IsAccountLoaded(nUser))
    {
        return;  // still signing in: try again next frame
    }
    d3_mod_set("season_convert", "-");  // whatever happens next, the request is used once
    if (!::Console::GamerProfile::IsHeroLoaded(nUser))
    {
        sD3ModSeasonConvertSay("no hero to convert");
        return;
    }

    const D3::Account::Digest & tAccountDigest = ::Console::GamerProfile::GetAccount(nUser).digest();
    D3::Hero::SavedDefinition tHero;
    tHero.CopyFrom(::Console::GamerProfile::GetHero(nUser));
    const uint32 uWas = tHero.digest().season_created();
    const bool bSeasonal = ::Console::UIOnlineActions::IsActiveSeason(uWas, tAccountDigest);
    char szText[160];
    const bool bHardcore = (tHero.digest().player_flags() & 1) != 0;  // PLAYERFLAG_HARDCORE
    const bool bSolo = (tHero.digest().player_flags2() & 1) != 0;
    if (bSeasonal == bToSeasonal)
    {
        // Asking again for the side the hero is already on still brings the cube powers over
        // from the other side: heroes converted before the cube was carried get them this way.
        bool bCubeUnlocked = false;
        const int nCubeAdded = D3ModSeasonConvertCarryCube(::Console::GamerProfile::GetAccount(nUser), bHardcore, bSolo, bToSeasonal, &bCubeUnlocked);
        if (nCubeAdded > 0 || bCubeUnlocked)
        {
            ::Console::GamerProfile::Save(nUser, ::Console::GamerProfile::SaveCallback());
            ::Console::Online::PartyUpdatePlayerHero(nUser);
            char szCube[96];
            sD3ModSeasonConvertCubeText(szCube, sizeof szCube, nCubeAdded, bCubeUnlocked);
            snprintf(szText, sizeof szText, "%s is already %s%s", tHero.digest().hero_name().c_str(),
                     bSeasonal ? "seasonal" : "non-seasonal", szCube);
        }
        else
        {
            snprintf(szText, sizeof szText, "%s is already %s", tHero.digest().hero_name().c_str(), bSeasonal ? "seasonal" : "non-seasonal");
        }
        sD3ModSeasonConvertSay(szText);
        return;
    }
    uint32 uTo = 0;
    if (bToSeasonal)
    {
        uTo = OnlineService::GetSeasonNum();
        if (uTo == 0 || !::Console::UIOnlineActions::IsActiveSeason(uTo, tAccountDigest))
        {
            sD3ModSeasonConvertSay("no season is running: choose one with Season on Mods: World and Events first");
            return;
        }
    }
    tHero.mutable_digest()->set_season_created(uTo);
    bool bCubeUnlocked = false;
    const int nCubeAdded = D3ModSeasonConvertCarryCube(::Console::GamerProfile::GetAccount(nUser), bHardcore, bSolo, bToSeasonal, &bCubeUnlocked);
    ::Console::GamerProfile::SetHero(nUser, tHero);  // the loaded hero and the hero list's entry
    ::Console::GamerProfile::Save(nUser, ::Console::GamerProfile::SaveCallback());
    ::Console::Online::PartyUpdatePlayerHero(nUser);
    // The party's next game is seasonal or not by its own settings, taken from the hero when one
    // is chosen (UIConsoleHeroSelect.cpp); left as they were, Continue refuses the changed hero.
    ::Console::Online::GameParams tGameParams;
    if (::Console::Online::PartyIsInParty() && ::Console::Online::PartyIsHost() && ::Console::Online::PartyGetGameParams(tGameParams))
    {
        ::Console::UIOnlineActions::SetGameParamsForHero(::Console::GamerProfile::GetAccount(nUser), tHero, tGameParams);
        ::Console::Online::PartySetGameParams(tGameParams);
    }
    // "Create Seasonal Hero" shows only without one: look through the heroes again.
    if (::Console::Online::IsSeasonsInitialized() && OnlineService::GetSeasonState() == OnlineService::SEASON_STATE_ACTIVE)
    {
        ::UIMainMenu::Console::sCheckForSeasonalHero(nUser);
    }
    char szCube[96];
    sD3ModSeasonConvertCubeText(szCube, sizeof szCube, nCubeAdded, bCubeUnlocked);
    snprintf(szText, sizeof szText, "%s is now %s (season %u -> %u)%s", tHero.digest().hero_name().c_str(),
             bToSeasonal ? "seasonal" : "non-seasonal", uWas, uTo, szCube);
    sD3ModSeasonConvertSay(szText);
}
