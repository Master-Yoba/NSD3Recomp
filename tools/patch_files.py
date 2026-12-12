#!/usr/bin/env python3
"""Read and write the decomp patch files in patches/.

The decomp is never edited. Each change to the game is a patch in patches/<decomp path>.patch
(patches/X/Client/CHero.cpp.patch changes the decomp's src/X/Client/CHero.cpp), applied to a copy
of that file at build time by tools/patch_source.py. docs/PATCHES.md describes the format:

    # Comments explain the patch below them.
    @@ patch fix                      (kind: fix, mod or port)
    @@ when D3_NO_SWITCH              (optional: a CMake condition; the patch is left out if false)
    @@ find
    <text that must appear exactly once in the file>
    @@ replace
    <what it becomes>
    @@ end

    @@ append mod                     (adds lines after the end of the file)
    #include "@PROJECT_SOURCE_DIR@/src/mods/followers_spawn.inc"
    @@ end

The patches of one file apply in order, so a later one may find text an earlier one wrote.
@PROJECT_SOURCE_DIR@ stands for the NSD3Recomp checkout.

    patch_files.py cmake <patches dir> <out.cmake>
        Write the CMake calls for every patch (cmake/DecompSources.cmake includes them).
    patch_files.py new <decomp checkout> <decomp path> <edited copy> --kind KIND [--when COND]
        Compare an edited copy of a decomp file with the original (with the file's existing
        patches applied first) and add the differences to its patch file, each as a find/replace
        whose find text appears exactly once. Edit the comment it leaves above each new patch.
    patch_files.py list <patches dir>
        Count the patches by kind.
"""
import argparse
import difflib
import pathlib
import re
import sys

KINDS = ("fix", "mod", "port")


class PatchError(Exception):
    pass


def parse(path):
    """Return the patches of one file: dicts with op (patch/append), kind, when, find and replace
    (or text, for append), comment and line."""
    lines = pathlib.Path(path).read_text(encoding="utf-8").split("\n")
    patches = []
    comment = []
    i = 0

    def body_until(markers, p):
        nonlocal i
        body = []
        while i < len(lines) and lines[i] not in markers:
            body.append(lines[i])
            i += 1
        if i >= len(lines):
            raise PatchError(f"{path}:{p['line']}: no '{markers[0]}'")
        i += 1
        return "\n".join(body)

    while i < len(lines):
        line = lines[i]
        if not line.startswith("@@"):
            if line.startswith("#"):
                comment.append(line)
            elif line.strip():
                raise PatchError(f"{path}:{i + 1}: expected '@@ patch KIND', '@@ append KIND' or a comment")
            else:
                comment = []
            i += 1
            continue
        m = re.fullmatch(r"@@ (patch|append) (\w+)", line)
        if not m or m.group(2) not in KINDS:
            raise PatchError(f"{path}:{i + 1}: expected '@@ patch|append fix|mod|port'")
        p = {"op": m.group(1), "kind": m.group(2), "when": None, "comment": comment, "line": i + 1}
        comment = []
        i += 1
        if i < len(lines) and lines[i].startswith("@@ when "):
            p["when"] = lines[i][len("@@ when "):].strip()
            i += 1
        if p["op"] == "patch":
            if i >= len(lines) or lines[i] != "@@ find":
                raise PatchError(f"{path}:{i + 1}: expected '@@ find'")
            i += 1
            p["find"] = body_until(("@@ replace",), p)
            p["replace"] = body_until(("@@ end",), p)
            if not p["find"]:
                raise PatchError(f"{path}:{p['line']}: empty find text")
        else:
            p["text"] = body_until(("@@ end",), p)
        patches.append(p)
    return patches


def patch_files(root):
    root = pathlib.Path(root)
    return sorted(root.rglob("*.patch"))


def decomp_path(root, f):
    return f.relative_to(root).as_posix()[: -len(".patch")]


def bracket(text):
    n = 0
    while f"]{'=' * n}]" in text or text.endswith("]" + "=" * n):
        n += 1
    eq = "=" * (n + 1)
    # A newline right after the opening bracket is dropped by CMake: add one so a leading one stays.
    return f"[{eq}[\n{text}]{eq}]"


def cmake_text(var, text):
    out = f"set({var} {bracket(text)})\n"
    if "@PROJECT_SOURCE_DIR@" in text:
        out += f'string(REPLACE "@PROJECT_SOURCE_DIR@" "${{PROJECT_SOURCE_DIR}}" {var} "${{{var}}}")\n'
    return out


def cmd_cmake(args):
    root = pathlib.Path(args.patches)
    out = ["# Written by tools/patch_files.py from patches/: do not edit.\n"]
    for f in patch_files(root):
        rel = decomp_path(root, f)
        out.append(f"set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS {bracket(str(f.resolve()))})\n")
        for p in parse(f):
            body = ""
            if p["op"] == "patch":
                body += cmake_text("_d3_find", p["find"]) + cmake_text("_d3_replace", p["replace"])
                body += f'd3_patch_source_lines("{rel}" "${{_d3_find}}" "${{_d3_replace}}")\n'
            else:
                body += cmake_text("_d3_append", p["text"])
                body += 'd3_patch_encode(_d3_append "${_d3_append}")\n'
                body += f'd3_patch_source("{rel}" --append "${{_d3_append}}")\n'
            if p["when"]:
                body = f"if({p['when']})\n{body}endif()\n"
            out.append(f"# {f.name}:{p['line']} ({p['kind']})\n{body}")
    text = "".join(out)
    path = pathlib.Path(args.out)
    if not path.exists() or path.read_text(encoding="utf-8") != text:
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding="utf-8")


def cmd_list(args):
    root = pathlib.Path(args.patches)
    counts = {k: 0 for k in KINDS}
    files = 0
    for f in patch_files(root):
        files += 1
        for p in parse(f):
            counts[p["kind"]] += 1
    print(f"{sum(counts.values())} patches in {files} files: " + ", ".join(f"{v} {k}" for k, v in counts.items()))


def apply_existing(text, patches):
    for p in patches:
        if p["when"]:
            continue  # conditional patches depend on the build; leave them out of the base
        if p["op"] == "patch":
            if text.count(p["find"]) != 1:
                raise PatchError(f"an existing patch no longer applies: {p['find'][:60]!r}")
            text = text.replace(p["find"], p["replace"])
    return text


def cmd_new(args):
    root = pathlib.Path(__file__).resolve().parent.parent / "patches"
    pfile = root / (args.path + ".patch")
    original = (pathlib.Path(args.decomp) / "src" / args.path).read_text()
    existing = parse(pfile) if pfile.exists() else []
    base = apply_existing(original, existing)
    edited = pathlib.Path(args.edited).read_text()
    a = base.split("\n")
    b = edited.split("\n")
    blocks = []
    for tag, i1, i2, j1, j2 in difflib.SequenceMatcher(None, a, b, autojunk=False).get_opcodes():
        if tag == "equal":
            continue
        # Widen with whole lines of context until the find text is unique in the file.
        lo, hi = i1, i2
        while True:
            find = "\n".join(a[lo:hi])
            if find and base.count(find) == 1:
                break
            if lo == 0 and hi == len(a):
                raise PatchError("could not make a unique find text")
            lo = max(lo - 1, 0)
            hi = min(hi + 1, len(a))
        repl = "\n".join(a[lo:i1] + b[j1:j2] + a[i2:hi])
        blocks.append((lo, hi, find, repl))
    # Blocks whose context overlaps are merged into one.
    merged = []
    for blk in blocks:
        if merged and blk[0] < merged[-1][1]:
            raise PatchError("two changes are too close together: edit them as one, or make one at a time")
        merged.append(blk)
    if not merged:
        print("no changes")
        return
    out = []
    for _, _, find, repl in merged:
        out.append(f"\n# TODO: say what this changes and why.\n@@ patch {args.kind}\n")
        if args.when:
            out.append(f"@@ when {args.when}\n")
        out.append(f"@@ find\n{find}\n@@ replace\n{repl}\n@@ end\n")
    pfile.parent.mkdir(parents=True, exist_ok=True)
    if not pfile.exists():
        pfile.write_text(f"# Patches to the decomp's src/{args.path} (docs/PATCHES.md).\n", encoding="utf-8")
    with pfile.open("a", encoding="utf-8") as f:
        f.write("".join(out))
    print(f"{len(merged)} patch(es) added to {pfile}")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    c = sub.add_parser("cmake")
    c.add_argument("patches")
    c.add_argument("out")
    l = sub.add_parser("list")
    l.add_argument("patches")
    n = sub.add_parser("new")
    n.add_argument("decomp")
    n.add_argument("path")
    n.add_argument("edited")
    n.add_argument("--kind", required=True, choices=KINDS)
    n.add_argument("--when")
    args = ap.parse_args()
    try:
        {"cmake": cmd_cmake, "list": cmd_list, "new": cmd_new}[args.cmd](args)
    except PatchError as e:
        sys.exit(f"patch_files: {e}")


if __name__ == "__main__":
    main()
