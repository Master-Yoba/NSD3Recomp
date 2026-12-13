# SPDX-License-Identifier: GPL-3.0-or-later
"""route.py: plays the smoothness route with a build and keeps its log, for compare.py.

    python3 tools/smoothness/route.py --exe <build>/d3.exe --save <test save folder> --route <route>.json
        --out <scratch folder> [--runs 2] [--busy] [--snapshots] [--label dev-abc1234]

Each run copies the test save to a scratch folder of its own (the original is never played),
starts the game hidden (D3_WINDOW_HIDDEN=1) with the frame-pacing log on and the route's
scripted input, lets it play for the route's length, ends it and keeps its log as
<out>/<label>/run<N>-<variant>.log. Then it writes <out>/<label>/summary.json with compare.py.

--busy plays each run a second time with other work on the computer (a busy-PC variant):
half of the processor's cores kept busy, as a game would share them with a browser or a
download. --snapshots turns hitch snapshots on (frame_log = 2): they add a little work in
long frames, so compare builds without them and use them to see why a hitch happened.

The route (a JSON file; route-template.json shows the fields) names the game's environment
for the run: the scripted input (D3_INPUT_SCRIPT: entering the game, a rift, act changes), a
forced stall every so often (D3_TEST_STALL), and how long to play. Game data and saves stay on
the test computer: nothing from them is written into this repository.

Waits while two copies of the game already run (the test PC's rule: at most two at once).
"""
import argparse
import json
import multiprocessing
import os
import pathlib
import shutil
import subprocess
import sys
import time

HERE = pathlib.Path(__file__).resolve().parent
GAME_NAMES = ("d3.exe", "sanctuary-probe.exe")
MAX_GAMES = 2


def running_games():
    if os.name != "nt":
        return 0
    out = subprocess.run(["tasklist", "/fo", "csv", "/nh"], capture_output=True, text=True, check=False).stdout.lower()
    return sum(out.count(f'"{name}"') for name in GAME_NAMES)


def wait_for_room():
    while running_games() >= MAX_GAMES:
        print("two games are running: waiting", flush=True)
        time.sleep(30)


def copy_save(source, target):
    """A fresh copy of the test save. A copy from a network share keeps the share's Hidden mark
    on the save's marker file, which the game then cannot rewrite as it upgrades the save (it
    refuses the folder and quits), so the marks are cleared."""
    shutil.rmtree(target, ignore_errors=True)
    shutil.copytree(source, target)
    if os.name == "nt":
        subprocess.run(["attrib", "-h", "-r", "-s", str(target / "*"), "/s", "/d"], capture_output=True, check=False)


def burn(stop):
    while not stop.is_set():
        sum(i * i for i in range(10000))


def play(exe, save, route, log, variant, snapshots):
    env = dict(os.environ)
    env.update({k: str(v) for k, v in route.get("env", {}).items()})
    env.update({"D3_FRAME_LOG": "2" if snapshots else "1", "D3_WINDOW_HIDDEN": "1", "D3_SAVE_DIR": str(save)})
    if route.get("input"):
        env["D3_INPUT_SCRIPT"] = route["input"]
    if route.get("stall"):
        env["D3_TEST_STALL"] = route["stall"]
    burners, stop = [], None
    if variant == "busy":
        stop = multiprocessing.Event()
        burners = [multiprocessing.Process(target=burn, args=(stop,), daemon=True)
                   for _ in range(max(1, (os.cpu_count() or 2) // 2))]
        for p in burners:
            p.start()
    wait_for_room()
    with open(log, "wb") as out:
        game = subprocess.Popen([str(exe)], cwd=str(exe.parent), env=env, stdout=out, stderr=subprocess.STDOUT)
        try:
            game.wait(timeout=float(route.get("seconds", 360)))
        except subprocess.TimeoutExpired:
            game.terminate()
            try:
                game.wait(timeout=30)
            except subprocess.TimeoutExpired:
                game.kill()
    if stop:
        stop.set()
        for p in burners:
            p.join(timeout=5)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--exe", type=pathlib.Path, required=True)
    ap.add_argument("--save", type=pathlib.Path, required=True, help="the test save; copied, never played itself")
    ap.add_argument("--route", type=pathlib.Path, required=True)
    ap.add_argument("--out", type=pathlib.Path, required=True)
    ap.add_argument("--label", default="build")
    ap.add_argument("--runs", type=int, default=2)
    ap.add_argument("--busy", action="store_true")
    ap.add_argument("--snapshots", action="store_true")
    args = ap.parse_args()
    route = json.loads(args.route.read_text())
    folder = args.out / args.label
    folder.mkdir(parents=True, exist_ok=True)
    logs = []
    for n in range(1, args.runs + 1):
        for variant in ("quiet", "busy") if args.busy else ("quiet",):
            save = folder / f"save-run{n}-{variant}"
            copy_save(args.save, save)
            log = folder / f"run{n}-{variant}.log"
            print(f"{args.label}: run {n} ({variant}), {route.get('seconds', 360)} s", flush=True)
            play(args.exe.resolve(), save.resolve(), route, log, variant, args.snapshots)
            shutil.rmtree(save, ignore_errors=True)
            if "frames: pacing log on" not in log.read_text(errors="replace"):
                tail = log.read_text(errors="replace").strip().splitlines()[-5:]
                print(f"run {n} ({variant}) wrote no frame log: the game did not get going. The end of its log:")
                print("\n".join(f"    {line}" for line in tail))
                return 1
            logs.append(log)
    return subprocess.call([sys.executable, str(HERE / "compare.py"), *map(str, logs), "--json", str(folder / "summary.json")])


if __name__ == "__main__":
    sys.exit(main())
