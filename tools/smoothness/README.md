# Smoothness route

A fixed six-minute play of the game, run the same way on every build, so that a change that
brings back stutter or the world speeding up after a hitch shows before a release does.
Run it on dev and on each release candidate, and compare with the last release.

```
python3 tools/smoothness/route.py --exe <build>/d3.exe --save <test save> --route <route>.json \
    --out <scratch> --label v0.4.54-rc1 --runs 2 --busy
python3 tools/smoothness/compare.py --baseline <scratch>/v0.4.53/summary.json <scratch>/v0.4.54-rc1/summary.json
```

- `route.py` plays the route `--runs` times (and again with half the cores busy with `--busy`),
  each from a fresh copy of the test save, hidden, with the frame-pacing log on, and writes
  `summary.json` from the logs. It waits while two games already run on the computer.
- `compare.py` exits 1 when the candidate is worse than the baseline on any measure by more
  than its tolerance (frame time percentiles, stutters and their total time a minute, frames of
  50 and 100 ms or more a minute, 250 ms hitches, frames where the client's clock was catching
  up), and lists where the stutters' time went ("why", by kind and thread) for both.
- The route file holds the scripted input (`D3_INPUT_SCRIPT`: entering the game, a waypoint to
  another act, a rift, a town portal), a forced main-thread stall every so often
  (`D3_TEST_STALL=<every s>:<ms>`, to check how the clock copes) and its length.
  `route-template.json` shows the fields; the timings belong to the test save, so the route
  itself lives with the save on the test computer, not here.

Keep game data, saves and logs on the test computer. Logs name no folders or people, but
attach only summaries to anything public.
