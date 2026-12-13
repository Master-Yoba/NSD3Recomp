# SPDX-License-Identifier: GPL-3.0-or-later
"""hitch_symbols.py: names the functions in a d3.log's hitch snapshots.

    python3 tools/hitch_symbols.py <d3.log> <the build's d3.exe or d3> [--symbolizer llvm-symbolizer]

The frame-pacing log's hitch snapshots (setting frame_log = 2, src/host/hitch.cpp) list the
functions a slow main-thread frame was in as offsets into the game's executable
("d3.exe+0x1a2b3c"). Offsets only mean something for the very build that wrote the log, so run
this against that build's executable (a player's own build: ask for their d3.exe with the log).
It prints the log's hitch lines again with each offset's function, file and line, using
llvm-symbolizer (LLVM's, as in the release toolchain) and the executable's debug information.
Without debug information it prints "??"; build with symbols to get names.
"""
import argparse
import pathlib
import re
import shutil
import struct
import subprocess
import sys

OFFSET = re.compile(r"\b(d3(?:\.exe)?)\+0x([0-9a-fA-F]+)")


def image_base(exe: pathlib.Path) -> int:
    """The address the executable's offsets are counted from, as llvm-symbolizer sees it."""
    with open(exe, "rb") as f:
        head = f.read(4096)
    if head[:2] == b"MZ":                              # Windows PE: its preferred image base
        pe = struct.unpack_from("<I", head, 0x3C)[0]
        magic = struct.unpack_from("<H", head, pe + 24)[0]
        return struct.unpack_from("<Q", head, pe + 24 + 24)[0] if magic == 0x20B else struct.unpack_from("<I", head, pe + 24 + 28)[0]
    if head[:4] in (b"\xcf\xfa\xed\xfe", b"\xce\xfa\xed\xfe"):   # Mach-O: __TEXT starts at 4 GB
        return 0x100000000
    return 0                                            # ELF (position independent): from 0


def symbolize(exe: pathlib.Path, offsets, tool: str):
    base = image_base(exe)
    addresses = [hex(base + o) for o in offsets]
    out = subprocess.run([tool, "--obj", str(exe), "--functions=linkage", "--demangle", "--relativenames"],
                         input="\n".join(addresses) + "\n", capture_output=True, text=True, check=False).stdout
    blocks = [b.strip().splitlines() for b in out.strip().split("\n\n")]
    names = {}
    for offset, lines in zip(offsets, blocks):
        # An inlined frame prints several function/line pairs: the outermost (last) is the function.
        names[offset] = " ".join(lines[-2:]) if len(lines) >= 2 else (lines[0] if lines else "??")
    return names


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("log", type=pathlib.Path)
    ap.add_argument("exe", type=pathlib.Path)
    ap.add_argument("--symbolizer", default=shutil.which("llvm-symbolizer") or "llvm-symbolizer")
    args = ap.parse_args()
    lines = [l.rstrip("\n") for l in args.log.read_text(errors="replace").splitlines() if l.startswith("hitch:")]
    if not lines:
        print("no hitch lines in the log: was it written with the frame pacing log on, with hitch snapshots?")
        return 1
    offsets = sorted({int(m.group(2), 16) for l in lines for m in OFFSET.finditer(l)})
    try:
        names = symbolize(args.exe, offsets, args.symbolizer) if offsets else {}
    except FileNotFoundError:
        print(f"{args.symbolizer} was not found: pass --symbolizer with its path")
        return 2
    for l in lines:
        m = OFFSET.search(l)
        print(f"{l}  {names.get(int(m.group(2), 16), '')}" if m else l)
    return 0


if __name__ == "__main__":
    sys.exit(main())
