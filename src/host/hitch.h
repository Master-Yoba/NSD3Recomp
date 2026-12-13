// Why frames are slow, and hitch snapshots (hitch.cpp; the timers are src/compat/d3_why.h).
#pragma once

#include "compat/d3_why.h"

#ifdef __cplusplus
extern "C" {
#endif

// Turns the "why" timers on or off, and the hitch snapshots (the frame-pacing log, as it turns
// on or off or its setting changes). Any thread.
void d3_hitch_set(int why, int snapshots);
// The "why" sums since the last call, in microseconds: [0] the main thread's, [1] the thread
// that shows frames (when it is not the main thread); and starts them afresh. Called once a
// frame from the thread that shows frames, which this marks as that thread.
void d3_hitch_take(long long micros[2][D3_WHY_KINDS]);
// "main thread 240 ms waiting on locks, 120 ms reading files; drawing thread 30 ms making
// shaders and pipelines" for the kinds of 1 ms or more; 0 (and "") when none were.
int d3_hitch_describe(const long long micros[2][D3_WHY_KINDS], char * out, unsigned long size);
// The main thread, once a frame (AppIdle, by way of d3_game_pause_frame): its frame ended.
void d3_hitch_main_frame(void);

#ifdef __cplusplus
}
#endif
