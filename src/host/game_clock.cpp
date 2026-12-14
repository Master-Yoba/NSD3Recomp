// The client's clock above 60 frames a second (issue 247), and the frame log's "clock:" line.
#include "host/game_clock.h"
#include "host/frame_log.h"
#include "host/startup.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include <atomic>
#include <mutex>

extern "C" int d3_present_cap(void);        // src/gfx/null/nvn_null.cpp: frames a second presenting is paced to, 0 for none
extern "C" int d3_window_refresh(void);     // src/host/window.cpp: the display's refresh rate, 0 when unknown

// Once a frame, before the client updates, the game smooths the time it gives the client
// (sSmoothGameClockTime in X/Common/Game.cpp): each frame moves the clock on by a running
// average of the frame time instead of the time that passed. It was made for the consoles'
// 60 (or 30) frames a second: it starts at a 60th of a second and only lets go of the
// average when a frame is over 50 ms. Much faster than that, a hitch of 10 to 50 ms (loading
// a scene, a busy rift) lifts the average to several frames' worth: the clock then races
// ahead of real time, stops still until real time catches up (keeping the big average),
// races ahead again, and so on for many frames, longer the faster the frame rate. The game
// looks to speed up and slow down after every hitch.
//
// When frames are paced faster than 75 a second (the Frame cap, or with no cap the display's
// refresh rate), the frames are short and even enough (the renderer paces them to the
// microsecond, src/gfx/null/nvn_null.cpp) that the time itself is used, as on PC. Paced at 60
// or slower the game's own smoothing is kept, as it always was. The choice follows the pacing,
// not each frame's length, so a run of hitches does not flip it back and forth (the first
// version did, and each flip held the clock still for a frame). Only when neither the cap nor
// the refresh rate is known does it follow the frame rate, averaged over about a second.
// The clock never goes back when it changes from one to the other.
// D3_CLOCK_SMOOTH=1 when starting the game always smooths (as before), 0 never does.

namespace {

const int kFastAbove = 75;      // frames a second paced faster than this use the time itself
const double kFastBelow = 38;   // unknown pacing: game clock ticks (3000 a second) a frame, about 79 a second
const double kSlowAbove = 42;   // about 71 a second; between the two the last choice stands

struct Window
{
    unsigned frames = 0;
    unsigned raw = 0;           // frames that used the time itself
    unsigned held = 0;          // frames the clock did not move
    unsigned ahead = 0;         // frames the smoothed clock was ahead of real time
    double furthestAhead = 0;   // ms
    double furthestBehind = 0;  // ms
    unsigned ticks = 0;         // client ticks
    unsigned catchingUp = 0;    // ticks the predicted server time moved faster than one a tick
    double largestGap = 0;      // ticks between the server's time and the predicted one
    unsigned long long time = 0; // game clock ticks (3000 a second) the client was given
    unsigned blocked = 0;       // frames after one that waited on a file
    unsigned early = 0;         // of those, frames the game would have given a tick too soon
};

std::mutex & g_lock = *new std::mutex;
Window g_window;

int Forced()
{
    static const int forced = [] {
        const char * env = getenv("D3_CLOCK_SMOOTH");
        return env && *env ? (atoi(env) != 0 ? 1 : 0) : -1;
    }();
    return forced;
}

} // namespace

extern "C" unsigned long long d3_game_clock(unsigned long long now, unsigned long long smoothed)
{
    static bool started = false;
    static unsigned long long lastNow = 0, lastOut = 0;
    static double average = 50;     // ticks a frame
    static bool fast = false;

    if (started)
    {
        const long long step = (long long)(now - lastNow);
        if (step > 0 && step < 3000)
        {
            const double weight = step / 3000.0;   // about a second's worth of frames
            average = average * (1 - weight) + step * weight;
        }
    }
    const int forced = Forced();
    int paced = forced >= 0 ? 0 : d3_present_cap();
    if (forced < 0 && paced == 0)
    {
        paced = d3_window_refresh();
    }
    if (forced >= 0)
    {
        fast = forced == 0;
    }
    else if (paced > 0)
    {
        fast = paced > kFastAbove;
    }
    else if (average < kFastBelow)
    {
        fast = true;
    }
    else if (average > kSlowAbove)
    {
        fast = false;
    }
    unsigned long long out = fast ? now : smoothed;
    // The game's clock is 32 bits: compare by difference so its wrap (16 days) is no jump.
    if (started && (int)(unsigned)(out - lastOut) < 0)
    {
        out = lastOut;
    }
    {
        std::lock_guard<std::mutex> hold(g_lock);
        Window & w = g_window;
        w.frames++;
        w.raw += fast;
        w.held += started && out == lastOut;
        if (started)
        {
            w.time += (unsigned)(out - lastOut);
        }
        const double gap = (double)(int)(unsigned)(smoothed - now) / 3.0;   // ms the smoothing is ahead
        if (gap > 0)
        {
            w.ahead++;
            w.furthestAhead = gap > w.furthestAhead ? gap : w.furthestAhead;
        }
        else if (-gap > w.furthestBehind)
        {
            w.furthestBehind = -gap;
        }
    }
    started = true;
    lastNow = now;
    lastOut = out;
    return out;
}

// Issue 304: sUpdateClientClock (X/Client/CGame.cpp), after a frame that waited on a file
// (SNOManager::HasBlockedLastFrame), gives the client exactly one game tick (1/60 s) and lets go
// of the time it had kept back, however long the frame took: so the time spent waiting is not
// played out afterwards. That is what the consoles' 30 and 60 frames a second need. At 240 a
// second most frames are a quarter of a tick, and when a new area, monster or effect is loading
// many frames in a row wait a little: each one moved the world on a whole tick, up to 4 times
// as fast as time passed, and then the predicted server time had to be pulled back (the
// speed-ups players saw at the start of a session, while things load for the first time). Now
// the game's one tick is kept only when more than a tick passed in the frame (it then still
// leaves out the waiting); a shorter frame moves the client on by the time that passed, as any
// other frame does. D3_BLOCKED_TICK=1 when starting the game brings back the game's own way.
extern "C" int d3_game_clock_blocked(unsigned ticks)
{
    static const bool always = [] {
        const char * env = getenv("D3_BLOCKED_TICK");
        return env && *env && atoi(env) != 0;
    }();
    {
        std::lock_guard<std::mutex> hold(g_lock);
        g_window.blocked++;
        g_window.early += ticks == 0;
    }
    return always || ticks > 1;
}

namespace {
float g_gap = 0;    // the last error d3_game_clock_check saw (main thread)
}

extern "C" float d3_game_clock_gap(void)
{
    return g_gap;
}

// Issue 304: bursts. The 10 s "clock:" line can average a burst away (45 fast ticks in one
// second barely move a 600-tick window), so with the frame log on each burst gets a line of its
// own: "clock: burst at 52.3 s for 0.6 s: the world moved 41 ticks in 18 ticks of time (2.3x),
// the client 36". The world's ticks are the client's plus the predicted server time's easing in
// sClientCheckClock (a jump over 90 ticks, or a snap, is counted apart: it is a step, not a
// speed). A burst is any half second in which the world moved more than 1.2 times as far as
// time; it lasts until a half second is back under that. Main thread.
namespace {

std::atomic<int> g_burstLog{0};

struct Burst
{
    struct Step
    {
        double at;      // seconds since start
        float world;    // ticks the world moved
        unsigned client;
    };
    Step steps[1024];
    unsigned head = 0, count = 0;
    double world = 0;   // sums over the steps kept (the last kSpan)
    unsigned client = 0;
    bool in = false;
    double began = 0, worldIn = 0, timeIn = 0, lastAt = 0;
    unsigned clientIn = 0, jumps = 0;
};

const double kSpan = 0.5;
const double kFast = 1.2;
Burst g_burst;

void BurstStep(float world, unsigned client, bool jumped)
{
    Burst & b = g_burst;
    const double now = d3_startup_seconds();
    const unsigned n = sizeof b.steps / sizeof b.steps[0];
    if (b.count == n)
    {
        const Burst::Step & old = b.steps[b.head];
        b.world -= old.world;
        b.client -= old.client;
        b.head = (b.head + 1) % n;
        b.count--;
    }
    b.steps[(b.head + b.count++) % n] = {now, world, client};
    b.world += world;
    b.client += client;
    while (b.count > 1 && now - b.steps[b.head].at > kSpan)
    {
        const Burst::Step & old = b.steps[b.head];
        b.world -= old.world;
        b.client -= old.client;
        b.head = (b.head + 1) % n;
        b.count--;
    }
    const double span = now - b.steps[b.head].at;
    const bool full = span > kSpan * 0.8;
    const double time = span * 60.0;    // ticks of time in the steps kept, about
    const bool fast = full && b.world > time * kFast + 1;
    if (b.in)
    {
        const double dt = now - b.lastAt;
        b.worldIn += world;
        b.clientIn += client;
        b.timeIn += dt * 60.0;
        b.jumps += jumped;
    }
    b.lastAt = now;
    if (fast && !b.in)
    {
        b.in = true;
        b.began = b.steps[b.head].at;
        b.worldIn = b.world;
        b.clientIn = b.client;
        b.timeIn = time;
        b.jumps = 0;
    }
    else if (!fast && b.in && full)
    {
        b.in = false;
        if (g_burstLog.load(std::memory_order_relaxed))
        {
            d3_log_later("clock: burst at %.1f s for %.1f s: the world moved %.0f ticks in %.0f ticks of time (%.1fx), "
                         "the client %u%s\n",
                         b.began, now - b.began, b.worldIn, b.timeIn, b.timeIn > 0 ? b.worldIn / b.timeIn : 0.0,
                         b.clientIn, b.jumps ? "; the predicted server time jumped meanwhile" : "");
        }
    }
}

} // namespace

extern "C" void d3_game_clock_log(int on)
{
    g_burstLog.store(on, std::memory_order_relaxed);
}

extern "C" void d3_game_clock_check(float error, unsigned ticks)
{
    g_gap = error;
    if (ticks == 0)
    {
        return;
    }
    {
        // What sClientCheckClock does next (X/Client/CGame.cpp): eases by up to 3 ticks a tick
        // within 0.01 to 90 ticks a tick, else jumps.
        const float size = fabsf(error);
        float world = (float)ticks;
        bool jumped = false;
        if (size > 90.0f * ticks)
        {
            jumped = true;
        }
        else if (size >= 0.01f * ticks)
        {
            float unit = error / 90.0f;
            unit = unit < -1 ? -1 : unit > 1 ? 1 : unit;
            world += unit * 3.0f * ticks;
        }
        BurstStep(world, ticks, jumped);
    }
    // sClientCheckClock (X/Client/CGame.cpp) moves the predicted server time on by up to 3
    // more ticks a tick while it is off by 0.01 to 90 ticks a tick.
    const float size = fabsf(error);
    std::lock_guard<std::mutex> hold(g_lock);
    Window & w = g_window;
    w.ticks += ticks;
    if (size >= 0.5f * ticks && size <= 90.0f * ticks)
    {
        w.catchingUp += ticks;
    }
    w.largestGap = size > w.largestGap ? size : w.largestGap;
}

extern "C" int d3_game_clock_line(char * out, unsigned long size)
{
    Window w;
    {
        std::lock_guard<std::mutex> hold(g_lock);
        w = g_window;
        g_window = Window();
    }
    if (w.frames == 0 || size == 0)
    {
        return 0;
    }
    snprintf(out, size,
             "clock: %s on %u of %u frames; smoothed clock ahead on %u (up to %.1f ms), behind up to %.1f ms; "
             "held still %u; %u client ticks in %.1f ticks of time, predicted server time catching up on %u (gap up "
             "to %.1f ticks); %u frames after a wait on a file (%u a tick early%s)",
             Forced() == 1 ? "smoothing (D3_CLOCK_SMOOTH=1)" : "time itself", w.raw, w.frames, w.ahead,
             w.furthestAhead, w.furthestBehind, w.held, w.ticks, w.time / 50.0, w.catchingUp, w.largestGap, w.blocked,
             w.early, getenv("D3_BLOCKED_TICK") && atoi(getenv("D3_BLOCKED_TICK")) ? ", given anyway" : "");
    return 1;
}
