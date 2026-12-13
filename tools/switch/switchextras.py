#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""switchextras.py: the Switch edition's own content (the Legendary Portal Device for the amiibo
row) for a PS4-data build, taken from your own Switch copy (issue 345).

    python3 tools/switch/switchextras.py --switch /path/to/switch-copy --ps4 /path/to/PS4 --out <pack>

It works like the PS4 pack (tools/ps4/ps4pack.py) the other way round. It reads both copies'
file lists (CoreTOC.dat) and writes into the Loose Files folder (--out: the PS4 build's pack,
<data>/pack in a release, or save/2.7.7/loose) only what the PS4 copy does not have:

  * the Switch's data files the chosen content needs that the PS4's list lacks, each under its
    own number (Actor/<sno>.acr ...), named in switchextras-index.txt so the game adds them to
    its list. Which ones: every file whose name holds one of the content's keys (amiibo), then
    every Switch-only file those files name by number, until nothing new turns up. A file the
    PS4's list has (by number) is never written: the PS4's own copy is used.
  * the item rows: each of the Switch's GameBalance files holding a row the content needs that
    the PS4's tables lack is written under a new number and name (SwitchExtras_<name>), with every
    other row's name emptied, so the GBID the game makes from it as it loads the file
    (StringToGBID) is GBID_NONE, which it skips as it reads the tables (sLoadGBInfo). The game reads every GameBalance file in its list,
    so the PS4's tables stay as they are and only the new rows are added.
  * names: the string-list entries the Switch's lists have and the PS4's same lists lack, for
    each language both copies have, in switchextras-strings.txt (switchextras-strings.<locale>.txt
    for the others). The console's lists keep only a hash of each label; the Loose Files mod
    matches those (src/mods/loose_files.cpp).
  * inventory pictures: the handles the content's actors use that the PS4's picture list
    (Misc/2DInventory_table.dat) lacks, in switchextras-icons.txt, with the Switch's texture
    written under a new number when the PS4 has its own copy of that texture.

What it wrote is listed in switchextras.txt; --remove deletes those files and nothing else. The
PS4 pack's files and the PS4 copy are never changed. --report only prints what it would write.

The Switch copy is the folder you extracted your game into (exefs/ and romfs/, 2.7.7), or its
romfs/ folder. Nothing is decrypted: the archives are read as the game reads them.

Items are saved by GBID in your heroes' saves like any other item. The Portal Device's row is
in the PS4's own tables, so if the files are removed later the hero keeps the device (shown
without its picture, and it does nothing) and has it working again once they are back. An item
whose row only these files add would be dropped as the hero loads (ItemsValidateGeneratorParams
fails for a GBID the game does not know); nothing else in the save changes.
"""
import argparse
import os
import re
import struct
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(REPO, 'tools', 'ps4'))
sys.path.insert(0, os.path.join(REPO, 'tools', 'port10'))
from ps4pack import ARCHIVES, Archives, game_files, game_folders, languages, loose_name, stl_entries  # noqa: E402
from cpk import read_toc  # noqa: E402

B = 0x10                      # the file header before the definition
GAMEBALANCE_SNO = 20          # the decomp's SNOFiles.h
STRINGLIST_SNO = 42
TEXTURE_SNO = 44
ACTOR_SNO = 1
GBID_NONE = 0xFFFFFFFF
PREFIX = 'switchextras'
MANIFEST = PREFIX + '.txt'
INDEX = PREFIX + '-index.txt'
ICONS = PREFIX + '-icons.txt'
STRINGS = PREFIX + '-strings'   # + .txt, or .<locale>.txt
ITEM_COLLECTION = 0             # icons.txt's collection for item pictures (2DInventory)
NEW_SNO_BASE = 0x7E000000       # numbers given to rewritten files: far above Blizzard's

# What can be brought over: a name for --content, and the keys a file's or row's name must hold.
CONTENT = {
    'portal': ('amiibo',),     # the Legendary Portal Device, its scan portal, powers and spawner
}

# GameBalance tables whose rows carry a GBID (GameBalanceDefinition.h): (offset of the table's
# SerializeData in the definition, row size). Rows start with GBHeader {serName, szName, gbid}.
GB_TABLES = {
    'itemtypes': (0x18, 0x60),
    'items': (0x28, 0x320),
    'affixes': (0x78, 0x220),
    'labels': (0xa8, 0x20),
    'setbonuses': (0x168, 0xe0),
    'recipes': (0x1a8, 0x60),
}
ITEM_ACTOR = 0x18               # ItemDefinition.snoActor


def hash_label(s):
    """XHashKey<LPCSTR> (X/Sigma/RefString.cpp): a string list label's and a picture's handle."""
    h = 0
    for c in s.encode('latin1'):
        h = (h * 33 + (c - 256 if c > 127 else c)) & 0xFFFFFFFF
    return h


def switch_romfs(path):
    """The romfs folder of a Switch copy given as its folder (exefs/ + romfs/) or the romfs."""
    for p in (os.path.join(path, 'romfs'), path):
        if os.path.isdir(os.path.join(p, 'CPKs')):
            return p
    return None


def toc_of(arc, files):
    if 'coretoc.dat' not in files:
        return None
    return read_toc(arc.read(*files['coretoc.dat']))


def file_index(files):
    """{(folder lower, name lower): archive entry} from the archives' names (Actor\\Foo.acr)."""
    out = {}
    for low, entry in files.items():
        if '\\' not in low:
            continue
        folder, rest = low.split('\\', 1)
        out[(folder, os.path.splitext(rest)[0])] = entry
    return out


def group_folders(toc, index):
    """{group: archive folder} by matching the list's names to the archives' files."""
    votes = {}
    by_name = {}
    for (folder, name) in index:
        by_name.setdefault(name, set()).add(folder)
    for g, _, name in toc:
        for folder in by_name.get(name.lower(), ()):
            v = votes.setdefault(g, {})
            v[folder] = v.get(folder, 0) + 1
    return {g: max(v, key=v.get) for g, v in votes.items()}


def gb_rows(d):
    """[(table, row offset in d, gbid, name)] of a GameBalance file's rows that carry a GBID."""
    rows = []
    for table, (at, size) in GB_TABLES.items():
        if B + at + 8 > len(d):
            continue
        off, n = struct.unpack_from('<II', d, B + at)
        if not n or n % size or B + off + n > len(d):
            continue
        for i in range(n // size):
            r = B + off + i * size
            no, ns = struct.unpack_from('<II', d, r)
            name = ''
            if ns and B + no + ns <= len(d):
                name = d[B + no:B + no + ns].split(b'\0', 1)[0].decode('latin1', 'replace')
            # The files hold 0 for the GBID: the game makes each row's from its name as it loads
            # the file (GameBalanceGroupDef::Postprocess, StringToGBID: the lowercased name's hash).
            gbid = hash_label(name.lower()) if name else GBID_NONE
            rows.append((table, r, gbid, name))
    return rows


def ints(d):
    """Every aligned 32-bit value after the header (how the files name other files: by number)."""
    n = (len(d) - B) // 4
    return set(struct.unpack_from('<%dI' % n, d, B)) if n > 0 else set()


def inventory_table(arc, files):
    """Misc/2DInventory_table.dat: {handle: (texture, frame)} (ImageCollection.cpp)."""
    e = files.get('misc\\2dinventory_table.dat')
    if not e:
        return {}
    d = arc.read(*e)
    out = {}
    if len(d) >= 4 and struct.unpack_from('<I', d, 0)[0] == 0xBBCC0005:
        for i in range(4, len(d) - 11, 12):
            h, sno, frame = struct.unpack_from('<IiI', d, i)
            out[h] = (sno, frame)
    return out


def read_manifest(out):
    p = os.path.join(out, MANIFEST)
    if not os.path.exists(p):
        return []
    with open(p) as f:
        return [l.rstrip('\r\n') for l in f if l.strip() and not l.startswith('#')]


def remove(out):
    gone = 0
    for rel in read_manifest(out):
        p = os.path.join(out, rel)
        if os.path.exists(p):
            os.remove(p)
            gone += 1
    if os.path.exists(os.path.join(out, MANIFEST)):
        os.remove(os.path.join(out, MANIFEST))
    print('removed %d files from %s' % (gone, out))


class Plan:
    """What to write: {rel path: bytes}, the index lines, the strings and the pictures."""

    def __init__(self):
        self.files = {}
        self.index = []
        self.icons = []
        self.strings = {}       # locale or '' -> [lines]
        self.notes = []


def build(a, arc, sw_romfs, ps4):
    plan = Plan()
    keys = tuple(k for c in a.content for k in CONTENT[c])
    sw = game_files(arc, [sw_romfs], '', ARCHIVES.__contains__)
    ps = game_files(arc, ps4, '', ARCHIVES.__contains__)
    sw_toc, ps_toc = toc_of(arc, sw), toc_of(arc, ps)
    if sw_toc is None or ps_toc is None:
        raise SystemExit('no CoreTOC.dat in the %s copy\'s archives' % ('Switch' if sw_toc is None else 'PS4'))
    ps_by_sno = {sno: (g, n) for g, sno, n in ps_toc}
    sw_by_sno = {sno: (g, n) for g, sno, n in sw_toc}
    only = {}
    clash = 0
    for g, sno, n in sw_toc:
        if sno in ps_by_sno:
            if ps_by_sno[sno][1].lower() != n.lower():
                clash += 1
            continue
        only[sno] = (g, n)
    print('Switch list: %d files, PS4 list: %d, Switch-only: %d (%d numbers the PS4 uses for another name)'
          % (len(sw_toc), len(ps_toc), len(only), clash))
    sw_index = file_index(sw)
    folders = group_folders(sw_toc, sw_index)
    used = set(sw_by_sno) | set(ps_by_sno)

    def entry(sno):
        g, n = sw_by_sno[sno]
        f = folders.get(g)
        return sw_index.get((f, n.lower())) if f else None

    # The content's own files, then everything Switch-only they name by number.
    roots = sorted(s for s, (g, n) in only.items() if any(k in n.lower() for k in keys) and g != GAMEBALANCE_SNO)
    print('roots (%s): %s' % (', '.join(keys), ', '.join('%s/%s' % (folders.get(only[s][0], only[s][0]), only[s][1])
                                                         for s in roots) or 'none'))
    want, todo = set(), list(roots)
    data = {}
    while todo:
        s = todo.pop()
        if s in want:
            continue
        e = entry(s)
        if not e:
            plan.notes.append('%s (%d) is in the Switch\'s list but not its archives' % (only[s][1], s))
            continue
        want.add(s)
        d = arc.read(*e)
        data[s] = (e, d)
        if only[s][0] == GAMEBALANCE_SNO:
            continue
        todo.extend(v for v in ints(d) if v in only and v not in want and only[v][0] != GAMEBALANCE_SNO)

    # Item rows: the Switch's GameBalance rows the PS4's tables lack, chosen by name or by
    # pointing at one of the files above; then rows those rows point at (an item type).
    ps_gbids = set()
    for g, sno, n in ps_toc:
        if g == GAMEBALANCE_SNO:
            pe = ps.get('gamebalance\\%s.gam' % n.lower())
            if pe:
                ps_gbids.update(r[2] for r in gb_rows(arc.read(*pe)))
    sw_gb = {}
    for g, sno, n in sw_toc:
        if g == GAMEBALANCE_SNO:
            e = sw.get('gamebalance\\%s.gam' % n.lower())
            if e:
                d = arc.read(*e)
                sw_gb[sno] = (n, d, gb_rows(d))
    rows = {}   # gbid -> (gb sno, table, offset, name)
    for sno, (n, d, rs) in sw_gb.items():
        for table, r, gbid, name in rs:
            if gbid in (GBID_NONE, 0) or gbid in ps_gbids:
                continue
            hit = any(k in name.lower() for k in keys)
            if table == 'items' and struct.unpack_from('<I', d, r + ITEM_ACTOR)[0] in want:
                hit = True
            if hit:
                rows[gbid] = (sno, table, r, name)
    extra = True
    while extra:
        extra = False
        for gbid, (sno, table, r, name) in list(rows.items()):
            size = GB_TABLES[table][1]
            refs = set(struct.unpack_from('<%dI' % (size // 4), sw_gb[sno][1], r))
            for sno2, (n2, d2, rs2) in sw_gb.items():
                for t2, r2, g2, nm2 in rs2:
                    if g2 in refs and g2 not in rows and g2 not in ps_gbids and g2 not in (GBID_NONE, 0):
                        rows[g2] = (sno2, t2, r2, nm2)
                        extra = True
    print('item rows the PS4 lacks: %s' % (', '.join('%s (%s)' % (v[3], v[1]) for v in rows.values()) or 'none'))
    # Files those rows name (an item's actor, its powers) that the walk above did not reach.
    more = set()
    for gbid, (sno, table, r, name) in rows.items():
        size = GB_TABLES[table][1]
        more.update(v for v in struct.unpack_from('<%dI' % (size // 4), sw_gb[sno][1], r)
                    if v in only and v not in want and only[v][0] != GAMEBALANCE_SNO)
    todo = list(more)
    while todo:
        s = todo.pop()
        if s in want:
            continue
        e = entry(s)
        if not e:
            continue
        want.add(s)
        d = arc.read(*e)
        data[s] = (e, d)
        todo.extend(v for v in ints(d) if v in only and v not in want and only[v][0] != GAMEBALANCE_SNO)

    next_sno = [NEW_SNO_BASE]

    def new_sno():
        while next_sno[0] in used:
            next_sno[0] += 1
        used.add(next_sno[0])
        return next_sno[0]

    for s in sorted(want):
        e, d = data[s]
        g, n = only[s]
        plan.files[loose_name(e[1], s)] = d
        plan.index.append('%d %d %s' % (g, s, n))
    by_gb = {}
    for gbid, (sno, table, r, name) in rows.items():
        by_gb.setdefault(sno, set()).add(r)
    for sno, keep in sorted(by_gb.items()):
        n, d, rs = sw_gb[sno]
        out = bytearray(d)
        for table, r, gbid, name in rs:
            if r not in keep:
                no, ns = struct.unpack_from('<II', out, r)
                if ns:
                    out[B + no] = 0     # an empty name: StringToGBID gives GBID_NONE
        s = new_sno()
        struct.pack_into('<I', out, B, s)      # RequiredDefinitionHeader.snoHandle
        name = 'SwitchExtras_' + n
        plan.files['GameBalance/%d.gam' % s] = bytes(out)
        plan.index.append('%d %d %s' % (GAMEBALANCE_SNO, s, name))

    # Inventory pictures the files above use that the PS4's list lacks.
    sw_inv, ps_inv = inventory_table(arc, sw), inventory_table(arc, ps)
    handles = set()
    for s in want:
        if only[s][0] == ACTOR_SNO:
            handles.update(v for v in ints(data[s][1]) if v in sw_inv and v not in ps_inv)
    copied = {}
    for h in sorted(handles):
        tex, frame = sw_inv[h]
        if tex in want:
            plan.icons.append('%d %d %d %d' % (ITEM_COLLECTION, h, tex, frame))
            continue
        if tex in only:
            e = entry(tex)
            if e:
                plan.files[loose_name(e[1], tex)] = arc.read(*e)
                plan.index.append('%d %d %s' % (TEXTURE_SNO, tex, only[tex][1]))
                want.add(tex)
                plan.icons.append('%d %d %d %d' % (ITEM_COLLECTION, h, tex, frame))
            continue
        # The PS4 has its own copy of the sheet: the Switch's goes under a new number.
        if tex not in copied:
            e = entry(tex)
            if not e:
                plan.notes.append('picture %08x: texture %d not in the Switch\'s archives' % (h, tex))
                continue
            d = bytearray(arc.read(*e))
            s = new_sno()
            struct.pack_into('<I', d, B, s)
            plan.files['Textures/%d.tex' % s] = bytes(d)
            plan.index.append('%d %d SwitchExtras_%s' % (TEXTURE_SNO, s, sw_by_sno[tex][1]))
            copied[tex] = s
        plan.icons.append('%d %d %d %d' % (ITEM_COLLECTION, h, copied[tex], frame))

    # Names: entries of the lists both copies have that only the Switch's holds, for each language.
    sw_langs, ps_langs = languages([sw_romfs]), languages(ps4)
    for loc in sorted(set(sw_langs) & set(ps_langs)):
        names = set(ARCHIVES) | {loc + '_' + x for x in ARCHIVES}
        swl = game_files(arc, [sw_romfs], 'stringlist\\', names.__contains__, loc)
        psl = game_files(arc, ps4, 'stringlist\\', names.__contains__, loc)
        lines = []
        for low, e in sorted(swl.items()):
            if low not in psl:
                continue
            sd, pd = arc.read(*e), arc.read(*psl[low])
            have = {h for h, _ in stl_entries(pd[B:])}
            sno = struct.unpack_from('<I', pd, B)[0]
            for h, t in stl_entries(sd[B:]):
                if h in have:
                    continue
                text = t.split(b'\0', 1)[0].decode('utf-8', 'replace')
                text = text.replace('\\', '\\\\').replace('\n', '\\n').replace('\t', '\\t').replace('\r', '')
                lines.append('%d\t#%08x\t%s' % (sno, h, text))
        plan.strings[loc] = lines
    for n in plan.notes:
        print('note: ' + n)
    return plan


def write(a, plan, out):
    mine = set(read_manifest(out))
    written = []
    kept = []
    os.makedirs(out, exist_ok=True)

    def put(rel, data):
        p = os.path.join(out, rel)
        if os.path.exists(p) and rel not in mine:
            kept.append(rel)
            return
        os.makedirs(os.path.dirname(p) or out, exist_ok=True)
        with open(p + '.part', 'wb') as f:
            f.write(data)
        os.replace(p + '.part', p)
        written.append(rel)

    for rel, d in sorted(plan.files.items()):
        put(rel, d)
    head = '# Written by tools/switch/switchextras.py from your Switch copy (issue 345)\n'
    put(INDEX, (head + ''.join(l + '\n' for l in plan.index)).encode())
    put(ICONS, (head + ''.join(l + '\n' for l in plan.icons)).encode())
    first = 'enUS' if 'enUS' in plan.strings else (sorted(plan.strings)[0] if plan.strings else None)
    for loc, lines in plan.strings.items():
        rel = STRINGS + ('.txt' if loc == first else '.%s.txt' % loc)
        put(rel, (head + ''.join(l + '\n' for l in lines)).encode('utf-8'))
    for rel in sorted(mine - set(written)):
        p = os.path.join(out, rel)
        if os.path.exists(p):
            os.remove(p)
    with open(os.path.join(out, MANIFEST), 'w') as f:
        f.write('# Written by tools/switch/switchextras.py; --remove deletes these.\n')
        f.writelines(rel + '\n' for rel in sorted(written))
    if kept:
        print('%d files already in %s were not ours and were left alone (first: %s)' % (len(kept), out, kept[0]))
    return written


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('--switch', help='your Switch copy: the folder holding exefs/ and romfs/ (2.7.7), or its romfs/')
    ap.add_argument('--ps4', action='append', default=[],
                    help='your PS4 copy, as for tools/ps4/ps4pack.py (its game folder, or base game and update side by side)')
    ap.add_argument('--out', default=os.path.join(REPO, 'save', '2.7.7', 'loose'),
                    help='the Loose Files folder the PS4 build reads (a release\'s <data>/pack; default save/2.7.7/loose)')
    ap.add_argument('--content', action='append', choices=sorted(CONTENT),
                    help='what to bring over (default: all of %s)' % ', '.join(sorted(CONTENT)))
    ap.add_argument('--report', action='store_true', help='print what would be written, and write nothing')
    ap.add_argument('--remove', action='store_true', help='delete what an earlier run wrote to --out, and stop')
    a = ap.parse_args()
    out = os.path.abspath(a.out)
    if a.remove:
        remove(out)
        return
    if not a.switch or not a.ps4:
        ap.error('--switch and --ps4 are needed')
    a.content = a.content or sorted(CONTENT)
    romfs = switch_romfs(a.switch)
    if not romfs:
        ap.error('%s has no romfs/CPKs' % a.switch)
    ps4 = game_folders(a.ps4)
    if not ps4:
        ap.error('--ps4 must name a folder holding CPKs/, or one holding such folders (base game and update)')
    t0 = time.time()
    arc = Archives()
    plan = build(a, arc, romfs, ps4)
    groups = {}
    for rel in plan.files:
        groups[rel.split('/', 1)[0]] = groups.get(rel.split('/', 1)[0], 0) + 1
    print('files: %d (%s), %.1f MB' % (len(plan.files), ', '.join('%s %d' % kv for kv in sorted(groups.items())),
                                         sum(len(d) for d in plan.files.values()) / 1e6))
    print('pictures: %d; names: %s' % (len(plan.icons), ', '.join('%s %d' % (l, len(v)) for l, v in sorted(plan.strings.items()))))
    if a.report:
        for l in plan.index:
            print('  ' + l)
        for l in plan.icons:
            print('  icon ' + l)
        return
    written = write(a, plan, out)
    print('done in %.0f s: %d files in %s' % (time.time() - t0, len(written), out))


if __name__ == '__main__':
    main()
