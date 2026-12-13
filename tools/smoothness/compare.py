# SPDX-License-Identifier: GPL-3.0-or-later
"""compare.py: how smooth a run was, from its d3.log, and whether a build got worse.

    python3 tools/smoothness/compare.py <run>/d3.log [<run2>/d3.log ...] --json out.json
    python3 tools/smoothness/compare.py --baseline last-release.json candidate.json

The first form reads logs written with the frame-pacing log on (D3_FRAME_LOG=1 or 2) and sums
them: frame time percentiles, stutters and how long they took, frames of 50, 100 and 250 ms
or more, what the stutters' "why" says the time went on (src/compat/d3_why.h), hitch
snapshots, and the clock's catch-up. Several logs (runs of one build) are added together.

The second form compares two such summaries, a build against the last release, and exits 1
when the candidate is worse on any measure by more than its tolerance.

tools/smoothness/README.md says how the runs are made.
"""
import argparse
import json
import pathlib
import re
import sys

STUTTER = re.compile(r"^frames: stutter at ([\d.]+) s: ([\d.]+) ms")
TEST_STALL = re.compile(r"^hitch: test stall of \d+ ms at ([\d.]+) s")
UNLISTED = re.compile(r"^frames: (\d+) more stutters? in those")
WINDOW = re.compile(r"^frames: ([\d.]+) s: (\d+) frames, .*?; (\d+) stutters?;")
SUMMARY = re.compile(r"^frames: (?:at exit|since turned on): ([\d.]+) s, (\d+) frames, [\d.]+ a second; median ([\d.]+) ms, "
                     r"99% under ([\d.]+) ms, 99\.9% under ([\d.]+) ms")
BUCKETS = re.compile(r"^frames: frames by length: (.*)")
WHY_PART = re.compile(r"([\d.]+) ms ([a-z ]+?)(?:,|$)")
HITCH = re.compile(r"^hitch: main thread frame of (\d+) ms at ([\d.]+) s")
FORCED_WITHIN = 1.5     # seconds after a forced stall (D3_TEST_STALL) its frame is shown
CLOCK_CATCHUP = re.compile(r"predicted server time catching up on (\d+)")
CLOCK_WAITED = re.compile(r"the world waited for (\d+) stalled frames? \((\d+) ms")
CLOCK_JUMPED = re.compile(r"the client's clock jumped to the server's (\d+) times?")

# Measure: (worse when higher?, tolerance as a fraction, tolerance as an amount). A candidate is
# worse when it is past the baseline by both the fraction and the amount, so tiny counts don't
# flag noise (3 stutters against 2).
MEASURES = {
    "median_ms": (True, 0.05, 0.5),
    "p99_ms": (True, 0.10, 2.0),
    "p999_ms": (True, 0.15, 5.0),
    "stutters_per_min": (True, 0.20, 1.0),
    "stutter_ms_per_min": (True, 0.20, 50.0),
    "frames_50ms_per_min": (True, 0.20, 1.0),
    "frames_100ms_per_min": (True, 0.25, 0.5),
    "hitches_250ms": (True, 0.25, 1.0),
    "catchup_frames_per_min": (True, 0.25, 10.0),
}


def summarize(paths):
    s = {"runs": 0, "seconds": 0.0, "frames": 0, "stutters": 0, "stutter_ms": 0.0, "frames_50ms": 0, "frames_100ms": 0,
         "frames_250ms": 0, "hitches_250ms": 0, "why_ms": {}, "catchup_frames": 0, "world_waited": 0,
         "world_waited_ms": 0, "clock_jumps": 0, "test_stalls": 0, "forced_stutters": 0, "median_ms": 0.0, "p99_ms": 0.0, "p999_ms": 0.0}
    weighted = 0.0
    for path in paths:
        s["runs"] += 1
        last_summary = None

        def end_session():
            # Each time the log was on is a session; its last summary covers all of it.
            nonlocal last_summary, weighted
            if last_summary:
                seconds, frames = float(last_summary.group(1)), int(last_summary.group(2))
                s["seconds"] += seconds
                s["frames"] += frames
                for key, group in (("median_ms", 3), ("p99_ms", 4), ("p999_ms", 5)):
                    s[key] += float(last_summary.group(group)) * seconds
                weighted += seconds
            last_summary = None

        stalls = []

        def forced(at):
            return any(0 <= at - t <= FORCED_WITHIN for t in stalls)

        for line in pathlib.Path(path).read_text(errors="replace").splitlines():
            m = TEST_STALL.match(line)
            if m:
                # The route's own stalls are counted apart, so that a build is compared with
                # one whose log has none (any build before them) on the same footing.
                stalls.append(float(m.group(1)))
                s["test_stalls"] += 1
                continue
            if line.startswith("frames: pacing log on at") or line.startswith("frames: pacing log off at"):
                end_session()
                continue
            m = STUTTER.match(line)
            if m and forced(float(m.group(1))):
                s["forced_stutters"] += 1
                continue
            if m:
                ms = float(m.group(2))
                s["stutter_ms"] += ms
                s["frames_50ms"] += ms >= 50
                s["frames_100ms"] += ms >= 100
                s["frames_250ms"] += ms >= 250
                if "; why: " in line:
                    for part in line.split("; why: ", 1)[1].split("; "):
                        part = part.replace("main thread ", "main: ").replace("drawing thread ", "drawing: ")
                        who, _, rest = part.partition(": ")
                        for wm in WHY_PART.finditer(rest):
                            key = f"{who} {wm.group(2).strip()}"
                            s["why_ms"][key] = s["why_ms"].get(key, 0) + float(wm.group(1))
                continue
            m = UNLISTED.match(line)
            if m:
                continue    # counted in the window line's stutters
            m = WINDOW.match(line)
            if m:
                s["stutters"] += int(m.group(3))
                continue
            m = SUMMARY.match(line)
            if m:
                last_summary = m
                continue
            m = HITCH.match(line)
            if m:
                s["hitches_250ms"] += not forced(float(m.group(2)))
                continue
            if line.startswith("clock: "):
                for rx, key in ((CLOCK_CATCHUP, "catchup_frames"), (CLOCK_JUMPED, "clock_jumps")):
                    cm = rx.search(line)
                    if cm:
                        s[key] += int(cm.group(1))
                cm = CLOCK_WAITED.search(line)
                if cm:
                    s["world_waited"] += int(cm.group(1))
                    s["world_waited_ms"] += int(cm.group(2))
        end_session()
    s["stutters"] = max(0, s["stutters"] - s["forced_stutters"])
    for key in ("median_ms", "p99_ms", "p999_ms"):
        s[key] = round(s[key] / weighted, 2) if weighted else 0.0
    minutes = s["seconds"] / 60 or 1
    for key in ("stutters", "stutter_ms", "frames_50ms", "frames_100ms", "catchup_frames"):
        s[f"{key}_per_min"] = round(s[key] / minutes, 2)
    s["why_ms"] = {k: round(v) for k, v in sorted(s["why_ms"].items(), key=lambda kv: -kv[1])}
    return s


def compare(base, cand):
    worse = []
    if bool(base.get("test_stalls")) != bool(cand.get("test_stalls")):
        print("note: only one of the two has forced stalls (D3_TEST_STALL); their stutters are left out, but the "
              "percentiles still include them\n")
    print(f"{'measure':24} {'baseline':>10} {'candidate':>10}")
    for key, (higher_worse, frac, amount) in MEASURES.items():
        b, c = base.get(key, 0), cand.get(key, 0)
        delta = (c - b) if higher_worse else (b - c)
        bad = delta > amount and delta > abs(b) * frac
        print(f"{key:24} {b:>10} {c:>10}{'  WORSE' if bad else ''}")
        if bad:
            worse.append(key)
    kinds = sorted(set(base.get("why_ms", {})) | set(cand.get("why_ms", {})))
    if kinds:
        print("\nwhere stutter time went (ms, all runs):")
        for k in kinds:
            print(f"  {k:46} {base.get('why_ms', {}).get(k, 0):>8} {cand.get('why_ms', {}).get(k, 0):>8}")
    print("\nworse: " + (", ".join(worse) if worse else "nothing"))
    return 1 if worse else 0


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("logs", nargs="*", type=pathlib.Path)
    ap.add_argument("--json", type=pathlib.Path, help="write the summary here")
    ap.add_argument("--baseline", type=pathlib.Path, help="compare: the baseline summary, then the candidate's")
    args = ap.parse_args()
    if args.baseline:
        if len(args.logs) != 1:
            ap.error("--baseline takes one candidate summary")
        return compare(json.loads(args.baseline.read_text()), json.loads(args.logs[0].read_text()))
    if not args.logs:
        ap.error("give one or more d3.log files")
    s = summarize(args.logs)
    text = json.dumps(s, indent=2)
    if args.json:
        args.json.write_text(text + "\n")
    print(text)
    return 0 if s["frames"] else 1


if __name__ == "__main__":
    sys.exit(main())
