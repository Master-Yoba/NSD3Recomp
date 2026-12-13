// Issue 304: the world waits while the main thread is stuck.
//
// In a game this process hosts alone (single player or local co-op), the server runs on its own
// thread and the client on the main thread, and both take their time from GameClockGetTime
// (X/Common/Game.cpp). When the client's frame stalls (loading the files for a new area, say)
// the server keeps going. After a stall of 1 to 1.5 s the client's clock slips
// (sSlipTheClock, X/Client/CGame.cpp) and the predicted server time trails the server's by 60
// to 90 ticks, which sClientCheckClock closes at up to 4 times speed: the world races for a
// second or two after the load.
//
// Here the time GameClockGetTime gives every thread stops moving once the main thread has not
// finished a frame for a little longer than its frames take (g_holdAfter: 2.5 times the median of
// the last 61 frames, at least 20 ms and at most 250 ms), and the stalled time is taken out of
// the game's time when the main thread comes back, so the client and the server both see a short
// step and carry on at normal speed. A fixed 250 ms (the first version) still let the server get
// up to 15 ticks ahead in every stall of 0.1 to 0.6 s, which sClientCheckClock then closed at up
// to 1.5 times speed for 3 or 4 seconds: the speed-up players still saw after short hitches. The
// hold follows the frame rate, so ordinary frames never wait (at 30 frames a second it starts
// after about 83 ms; at 240, after 20 ms). Monsters do not act while the picture is stuck.
// Only while the client is in a game with no loading screen up (a loading screen's waits may
// need the server to go on) and every player in it is on this machine (a single player game is
// hosted as a network game; with a player from elsewhere the server's time must go on), and for
// at most kMaxHold of one stall, so a wait on the server that was not foreseen costs at most
// that long.
//
// A loading screen (entering a game, a waypoint, a town portal) is not paused: the server goes on
// while it is up, and the client comes out of it up to half a second behind (or, after a change
// of act, more than a second ahead), which sClientCheckClock would close by running the world
// fast (or slow) for a second or two. So for kSnapFor after a loading screen lifts in such a
// game, d3_game_pause_snap has sClientCheckClock set the predicted server time to the server's
// at once, as it does for a gap over 90 ticks; the loading screen's fade hides the step.
//
// Should the predicted server time still be more than kSnapGap ticks off in such a game (a hitch
// the hold came too late for, the server's own packets), d3_game_pause_snap also sets it at once:
// the step falls inside the hitch, where easing it would show as the world running fast.
//
// D3_STALL_PAUSE=0 when starting the game turns all of this off; D3_STALL_PAUSE=<ms> holds after
// that many ms instead of following the frame rate.
#include "host/game_clock.h"
#include "host/hitch.h"

#include <stdio.h>
#include <stdlib.h>

#include <math.h>

#include <algorithm>
#include <mutex>

namespace {

const unsigned kTicksPerSecond = 3000;              // the game clock's ticks (SigmaGetGameClockTicks)
const unsigned kMaxHold = 5 * kTicksPerSecond;     // the longest one stall is held
const unsigned kSnapFor = kTicksPerSecond;          // after a loading screen, the client's clock snaps
const unsigned kHoldLongest = kTicksPerSecond / 4;  // the hold starts after at most 250 ms
const unsigned kHoldShortest = kTicksPerSecond / 50; // and at least 20 ms
const float kSnapGap = 6.0f;                        // client ticks; steady play stays within about 2 to 4

// -1 to follow the frame rate (the default), 0 for off, or a fixed hold in raw ticks.
int Setting()
{
    static const int setting = [] {
        const char * env = getenv("D3_STALL_PAUSE");
        if (!env || !*env)
        {
            return -1;
        }
        const int ms = atoi(env);
        return ms > 0 ? (int)((unsigned)ms * kTicksPerSecond / 1000) : 0;
    }();
    return setting;
}

std::mutex & g_lock = *new std::mutex;
bool g_started = false;
bool g_pausable = false;    // at the main thread's last frame: a local game, no loading screen
unsigned g_lastFrame = 0;   // the raw clock at the main thread's last frame
unsigned g_offset = 0;      // ticks taken out of the game's time so far
bool g_snapping = false;    // a loading screen lifted less than kSnapFor ago (g_snapFrom)
unsigned g_snapFrom = 0;
unsigned g_frames[61];      // the last frames' lengths in such a game (raw ticks), for the hold
unsigned g_frameCount = 0;
unsigned g_holdAfter = kHoldLongest;

// Frame log counts (since the last d3_game_pause_line).
unsigned g_pauses = 0;
double g_pausedMs = 0;
double g_longestMs = 0;
unsigned g_snaps = 0;       // times a gap over kSnapGap was closed at once

// Ticks of the current stall that are held, for a raw clock reading <raw>.
unsigned HeldLocked(unsigned raw)
{
    const unsigned hold = Setting() >= 0 ? (unsigned)Setting() : g_holdAfter;
    if (!g_started || !g_pausable || hold == 0)
    {
        return 0;
    }
    const int since = (int)(raw - g_lastFrame);     // (the clock is 32 bits: by difference)
    if (since <= (int)hold)
    {
        return 0;
    }
    const unsigned over = (unsigned)since - hold;
    return over < kMaxHold ? over : kMaxHold;
}

} // namespace

// GameClockGetTime (patched): the game's time for a raw clock reading, any thread.
extern "C" unsigned d3_game_pause_time(unsigned raw)
{
    std::lock_guard<std::mutex> hold(g_lock);
    return raw - g_offset - HeldLocked(raw);
}

// The main thread, once a frame before it reads the clock (patched into AppIdle): <pausable>
// when the client is in a game this process hosts alone, with no loading screen up.
extern "C" void d3_game_pause_frame(unsigned raw, int pausable)
{
    d3_hitch_main_frame();      // the "why" sums and hitch snapshots, when the frame log has them on (hitch.cpp)
    std::lock_guard<std::mutex> hold(g_lock);
    const unsigned held = HeldLocked(raw);
    if (held > 0)
    {
        g_offset += held;
        const double ms = held * 1000.0 / kTicksPerSecond;
        g_pauses++;
        g_pausedMs += ms;
        g_longestMs = ms > g_longestMs ? ms : g_longestMs;
        static const bool log = [] {
            const char * env = getenv("D3_STALL_PAUSE_LOG");
            return env && *env && atoi(env) != 0;
        }();
        if (log)
        {
            fprintf(stderr, "clock: the world waited %.0f ms for a stalled frame\n", ms);
        }
    }
    if (pausable && !g_pausable && g_started && Setting() != 0)
    {
        g_snapping = true;      // into a local game, or out of a loading screen in one
        g_snapFrom = raw;
    }
    else if (!pausable || raw - g_snapFrom > kSnapFor)
    {
        g_snapping = false;
    }
    if (Setting() < 0 && g_started && g_pausable && pausable)
    {
        // Hold after 2.5 times the median frame of late (it was there at the frame before).
        const unsigned n = sizeof g_frames / sizeof g_frames[0];
        g_frames[g_frameCount++ % n] = raw - g_lastFrame;
        if (g_frameCount >= 30)
        {
            unsigned sorted[n];
            const unsigned have = g_frameCount < n ? g_frameCount : n;
            std::copy(g_frames, g_frames + have, sorted);
            std::nth_element(sorted, sorted + have / 2, sorted + have);
            g_holdAfter = std::min(std::max(sorted[have / 2] * 5 / 2, kHoldShortest), kHoldLongest);
        }
    }
    g_started = true;
    g_lastFrame = raw;
    g_pausable = pausable != 0;
}

// sClientCheckClock (patched), the main thread: nonzero when the predicted server time should be
// set to the server's at once rather than slewed (just after a loading screen in a local game, or
// when it is more than kSnapGap ticks off in one).
extern "C" int d3_game_pause_snap(void)
{
    const float gap = fabsf(d3_game_clock_gap());
    std::lock_guard<std::mutex> hold(g_lock);
    if (g_snapping)
    {
        return 1;
    }
    if (g_pausable && Setting() != 0 && gap > kSnapGap)
    {
        g_snaps++;
        return 1;
    }
    return 0;
}

// For the frame log: "; the world waited for 2 stalled frames (1180 ms, longest 1050 ms)" and
// "; the client's clock jumped to the server's 1 time", or
// "" when it did not.
extern "C" int d3_game_pause_line(char * out, unsigned long size)
{
    std::lock_guard<std::mutex> hold(g_lock);
    if (size == 0)
    {
        return 0;
    }
    out[0] = 0;
    if (g_pauses == 0 && g_snaps == 0)
    {
        return 0;
    }
    int n = 0;
    if (g_pauses > 0)
    {
        n = snprintf(out, size, "; the world waited for %u stalled frame%s (%.0f ms, longest %.0f ms)", g_pauses,
                     g_pauses == 1 ? "" : "s", g_pausedMs, g_longestMs);
    }
    if (g_snaps > 0 && n >= 0 && (unsigned long)n < size)
    {
        snprintf(out + n, size - n, "; the client's clock jumped to the server's %u time%s", g_snaps,
                 g_snaps == 1 ? "" : "s");
    }
    g_pauses = g_snaps = 0;
    g_pausedMs = g_longestMs = 0;
    return 1;
}
