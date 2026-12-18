#!/usr/bin/env python3
"""Exercise desktop setup without opening a browser or supplying game files."""

import json
import os
import re
import subprocess
import sys
import tempfile
import time
from pathlib import Path
from urllib.request import ProxyHandler, build_opener

ROOT = Path(__file__).resolve().parent.parent
START_URL = re.compile(rb"http://127\.0\.0\.1:[0-9]+/\?t=[a-zA-Z0-9_-]+")


def check_installer(env):
    launcher = "Diablo III.command" if sys.platform == "darwin" else "diablo3.sh"
    # Don't print the launcher's output: the loopback URL carries a session token.
    with tempfile.TemporaryFile() as output:
        proc = subprocess.Popen(
            [str(ROOT / launcher), "--no-open"],
            cwd=ROOT, env=env, stdout=output, stderr=subprocess.STDOUT,
        )
        try:
            deadline = time.monotonic() + 15
            match = None
            # Use a separate file position from the child's inherited stdout.
            while proc.poll() is None and time.monotonic() < deadline:
                match = START_URL.search(os.pread(output.fileno(), 8192, 0))
                if match:
                    break
                time.sleep(0.05)
            if not match or proc.poll() is not None:
                raise RuntimeError("Installer did not start its loopback page")
            request_url = match[0].decode("ascii").replace("/?", "/status?", 1)
            try:
                with build_opener(ProxyHandler({})).open(request_url, timeout=5) as response:
                    status = json.load(response)
            except (OSError, ValueError):
                raise RuntimeError("Installer did not return valid readiness JSON") from None
            steps = {step["id"]: step["ok"] for step in status["steps"]}
            if (status["ready"] is not False or status["running"] is not False
                    or any(steps.get(key) is not False for key in ("files", "data", "build"))):
                raise RuntimeError("An empty checkout reported unexpected setup readiness")
        finally:
            if proc.poll() is None:
                proc.terminate()
                try:
                    proc.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    proc.kill()
                    proc.wait(timeout=5)
    print("Checkout launcher reports not ready without a game copy")


def check_release(env):
    with tempfile.TemporaryDirectory(prefix="setup check ") as scratch:
        root = Path(scratch)
        empty = root / "empty copy"
        empty.mkdir()
        for name, extra, message in [
            ("missing copy", [], "wrong-input game Choose your game folder first."),
            ("empty copy", ["--game", str(empty), "--expect", "ps4"],
             "wrong-input game No CPKs folder"),
        ]:
            out = root / (name + " output")
            result = subprocess.run(
                [sys.executable, "-B", str(ROOT / "tools/release.py"), "--check",
                 "--data", str(out), *extra],
                cwd=ROOT, env=env, capture_output=True, text=True, timeout=15,
            )
            if result.returncode != 1 or not any(
                line.startswith(message) for line in result.stdout.splitlines()
            ):
                raise RuntimeError(f"Release preflight did not reject {name} as expected")
            if not out.is_dir() or any(out.iterdir()):
                raise RuntimeError(f"Release preflight left setup files for {name}")
    print("Release preflight rejects missing and empty copies without building")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="setup home ") as home:
        env = {key: value for key, value in os.environ.items()
               if not key.startswith(("D3_", "XDG_", "PYTHON", "RECOMPLAUNCHER_"))}
        env.update(HOME=home, PYTHONDONTWRITEBYTECODE="1")
        env.pop("SDL_VULKAN_LIBRARY", None)
        check_installer(env)
        check_release(env)
