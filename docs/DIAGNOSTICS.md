# Stutter diagnostics

Everything here is **off by default**. Turn it on to reproduce a problem, or ask a player to turn
it on when they send a log. While off, the timers cost one load and a branch and nothing is
logged.

## Frame pacing log (Options > Video, or `D3_FRAME_LOG`)

| Setting | `D3_FRAME_LOG` | What is logged to `logs/d3.log` |
|---|---|---|
| Off | `0` | nothing |
| On | `1` | `frames:` lines (src/host/frame_log.h): every 10 s, each stutter, summaries; each stutter says **why** |
| On + snapshots | `2` | the same, plus `hitch:` lines for main-thread frames of 250 ms or more |

### Why a stutter happened

A stutter line ends with where the frame's time went, for the game's main thread and the thread
that draws:

```
frames: stutter at 312.40 s: 394.0 ms (typical 16.7 ms; ...); why: main thread 240 ms waiting on locks,
120 ms reading files; drawing thread 18 ms making shaders and pipelines
```

The kinds (src/compat/d3_why.h) are: waiting on locks, waiting on other threads, reading files,
waiting for an area to load, preparing textures, making shaders and pipelines, waiting for the
GPU, and running extra game ticks (catching the clock up after a stall). Timers nest, and an outer
one counts only what its inner ones did not. Time is booked when a timer ends, against the frame
shown then: a long wait that began frames earlier (behind a loading screen, say) can make one
line's "why" longer than its frame. Otherwise what is left over is the game's own work. When the
main thread stalls, the drawing thread shows the same time as "waiting on other threads".

To time something new, wrap it: `{ D3WhyScope why(D3_WHY_FILE); ... }` (host code includes
`compat/d3_why.h`; patched game lines have it already).

### Hitch snapshots

With the setting at 2, once a main-thread frame has run for 50 ms its call stack is sampled every
4 ms until it ends. A frame of 250 ms or more (`D3_HITCH_MS=<ms>` changes it) is logged with the
functions most often on its stack:

```
hitch: main thread frame of 412 ms at 98.20 s; 89 stack samples from 50 ms on; why: 300 ms waiting on locks
hitch:   100% in,   0% itself  d3.exe+0x1a2b30
hitch:    71% in,  64% itself  d3.exe+0x4c0d10
```

The offsets belong to the build that wrote the log. `tools/hitch_symbols.py <d3.log> <that d3.exe>`
names them (file names only, no folders). Windows suspends the main thread just long enough to copy its stack; Linux and macOS
interrupt it with SIGPROF. Not on Android or iOS. At most 20 hitches a minute are logged.

## Smoothness route

`tools/smoothness/` plays a fixed route with a build and compares it with the last release; see its
README.

## Other switches

- `D3_STALL_PAUSE_LOG=1`: a line each time the world waits for a stalled frame (src/host/game_pause.cpp).
- `D3_TEST_STALL=<every s>:<ms>`: stalls the main thread on purpose (tests only).
