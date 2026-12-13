// Why a frame was slow: cheap timers around the kinds of work that stall a frame, summed for the
// game's main thread and for the thread that shows frames, and printed on the frame-pacing log's
// stutter lines ("why: main thread 240 ms waiting on locks, 120 ms loading files").
// src/host/hitch.cpp keeps the sums.
//
// Off unless the frame-pacing log is on (frame_log setting or D3_FRAME_LOG). While off, a timer
// costs one load of d3_why_enabled and a branch: no clock is read and nothing is stored.
//
// Included before every decomp source file (src/compat/d3_host_prefix.h), so a patched line in
// the game can time its work without declaring anything:
//   { D3WhyScope tD3Why(D3_WHY_AREA); ...the work... }
// Timers nest: time spent in an inner one is counted for the inner kind only, so the kinds of
// one frame add up to no more than the frame.
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

enum {
    D3_WHY_LOCK,        // waiting for a lock another thread holds (nn::os mutexes, reader/writer locks)
    D3_WHY_WAIT,        // waiting for another thread to signal (nn::os events, semaphores)
    D3_WHY_FILE,        // opening and reading files
    D3_WHY_AREA,        // waiting for an area's files (Prefetch active waits, scene reveals)
    D3_WHY_TEXTURE,     // preparing textures for the GPU (untiling, copying)
    D3_WHY_SHADER,      // making GPU shaders and pipelines
    D3_WHY_GPU,         // waiting for the GPU to finish a frame
    D3_WHY_CATCHUP,     // running extra game ticks in one frame to catch the clock up
    D3_WHY_KINDS
};

// Nonzero while the timers run (src/host/hitch.cpp). Read it with d3_why_on().
extern int d3_why_enabled;
static inline int d3_why_on(void) { return __atomic_load_n(&d3_why_enabled, __ATOMIC_RELAXED); }

// Starts a timer: returns 0 when the timers are off (then d3_why_end does nothing), else a time.
double d3_why_begin_on(void);
static inline double d3_why_begin(void) { return d3_why_on() ? d3_why_begin_on() : 0; }
// Ends the timer d3_why_begin started, counting its time (less any inner timer's) for <what>.
void d3_why_end_on(int what, double began);
static inline void d3_why_end(int what, double began) { if (began != 0) d3_why_end_on(what, began); }
// The same, counting only <part>/<whole> of its own time for <what> and the rest for nothing in
// particular (sUpdateSimulation running N ticks: the N-1 extra ones are catch-up).
void d3_why_end_part(int what, double began, unsigned part, unsigned whole);
// A timer started in one function and ended in another (Prefetch::BeginActiveWait and
// EndActiveWait), on the same thread: they must pair up.
void d3_why_push(void);
void d3_why_pop(int what);
// Work already timed by its caller (<seconds> long), with no timers inside it.
void d3_why_add(int what, double seconds);

#ifdef __cplusplus
}

struct D3WhyScope {
    int what;
    double began;
    explicit D3WhyScope(int w) : what(w), began(d3_why_begin()) {}
    ~D3WhyScope() { d3_why_end(what, began); }
    D3WhyScope(const D3WhyScope &) = delete;
    D3WhyScope & operator=(const D3WhyScope &) = delete;
};
#endif
