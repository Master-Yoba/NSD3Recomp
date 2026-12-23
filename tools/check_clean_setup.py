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
START_URL = re.compile(rb"http://127\.0\.0\.1:[0-9]+/\?t=[a-zA-Z0-9_-]+(?=\r?\n)")


def check_installer(env):
    launcher = "Diablo III.command" if sys.platform == "darwin" else "diablo3.sh"
    if sys.platform == "darwin":
        # Check the same prerequisite as the .command file before running it,
        # so a headless runner never enters the interactive CLT installer.
        try:
            clt = subprocess.run(["xcode-select", "-p"], env=env, capture_output=True, timeout=15)
        except subprocess.TimeoutExpired:
            raise RuntimeError("Timed out checking the macOS developer tools") from None
        if clt.returncode != 0:
            raise RuntimeError("The macOS runner has no selected developer tools")
    # Don't print the launcher's output: the loopback URL carries a session token.
    with tempfile.TemporaryFile() as output:
        proc = subprocess.Popen(
            [str(ROOT / launcher), "--no-open"],
            cwd=ROOT, env=env, stdin=subprocess.DEVNULL, stdout=output, stderr=subprocess.STDOUT,
        )
        try:
            deadline = time.monotonic() + 60
            match = None
            # Use a separate file position from the child's inherited stdout.
            while proc.poll() is None and time.monotonic() < deadline:
                match = START_URL.search(os.pread(output.fileno(), 8192, 0))
                if match:
                    break
                time.sleep(0.05)
            if not match or proc.poll() is not None:
                captured = os.pread(output.fileno(), 8192, 0)
                exit_code = proc.poll()
                if b"Apple's command line tools are needed" in captured:
                    reason = "requested interactive macOS developer tools setup"
                elif b"ModuleNotFoundError" in captured:
                    reason = "failed to import a Python module"
                elif b"Traceback (most recent call last)" in captured:
                    reason = "raised a Python exception before readiness"
                elif match:
                    reason = "stopped after printing the startup banner"
                else:
                    reason = "did not print a startup banner"
                raise RuntimeError(f"Installer {reason} ({len(captured)} output bytes, exit={exit_code})")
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
        # Avoid the PS4 conversion imports (NumPy) and any actual archives.
        partial = root / "partial Switch copy"
        (partial / "romfs").mkdir(parents=True)
        regular = root / "not a game.txt"
        regular.touch()
        for name, extra, message in [
            ("missing copy", [], "wrong-input game Choose your game folder first."),
            ("partial Switch copy", ["--game", str(partial), "--expect", "switch"],
             f"wrong-input game {partial} has no exefs\\main."),
            ("plain file", ["--game", str(regular), "--expect", "ps4"],
             f"wrong-input game {regular} is a file, not a folder"),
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
                raise RuntimeError(f"Release preflight did not reject {name} as expected "
                                   f"(exit={result.returncode}, stderr={bool(result.stderr)})")
            if not out.is_dir() or any(out.iterdir()):
                raise RuntimeError(f"Release preflight left setup files for {name}")
    print("Release preflight rejects missing and malformed copies without building")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="setup home ") as home:
        env = {key: value for key, value in os.environ.items()
               if not key.startswith(("D3_", "XDG_", "PYTHON", "RECOMPLAUNCHER_"))}
        env.update(HOME=home, PYTHONDONTWRITEBYTECODE="1")
        # Both entry scripts resolve python3 through PATH. Use the selected
        # runtime first, not a runner's fallback /usr/bin/python3.
        env["PATH"] = os.pathsep.join((str(Path(sys.executable).parent), os.defpath,
                                     os.environ.get("PATH", os.defpath)))
        env.pop("SDL_VULKAN_LIBRARY", None)
        check_installer(env)
        check_release(env)
