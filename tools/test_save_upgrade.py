# SPDX-License-Identifier: GPL-3.0-or-later
"""The desktop v1 -> console save upgrade (src/desktop/save_upgrade.cpp) on synthetic tables
and saves; no game file or generated table is read."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
KEY = 0x1122334455667788

# Message 0 (an account or hero) and 1 (a saved attribute), as the decomp's generator writes them.
TABLES = f"""
D3_UPGRADE_KEY({KEY:#x}ULL)
D3_UPGRADE_ROOT("account.dat", 0)
D3_UPGRADE_ROOT("heroes/*.dat", 0)
D3_UPGRADE_MESSAGE(0, "T.Root")
D3_UPGRADE_MESSAGE(1, "T.Attribute")
D3_UPGRADE_MESSAGE(2, "T.Item")
D3_UPGRADE_MESSAGE(3, "T.Partition")
D3_UPGRADE_FIELD(0, 100, 17, 1, 15, -1, 0)
D3_UPGRADE_FIELD(0, 101, 11, 2, 11, 1, 0)
D3_UPGRADE_FIELD(0, 102, 13, 3, 13, 0, 2)
D3_UPGRADE_FIELD(0, 103, 13, 5, 2, -1, 0)
D3_UPGRADE_FIELD(0, 104, 12, 6, 9, -1, 0)
D3_UPGRADE_FIELD(0, 105, 11, 7, 11, 3, 0)
D3_UPGRADE_FIELD(0, 106, 4, 8, 4, -1, 0)
D3_UPGRADE_FIELD(2, 100, 4, 1, 4, -1, 0)
D3_UPGRADE_FIELD(2, 101, 13, 2, 13, -1, 0)
D3_UPGRADE_FIELD(2, 102, 12, 3, 12, -1, 0)
D3_UPGRADE_FIELD(3, 100, 13, 1, 13, -1, 0)
D3_UPGRADE_FIELD(3, 101, 4, 2, 4, -1, 0)
D3_UPGRADE_FIELD(3, 102, 13, 3, 13, -1, 0)
D3_UPGRADE_FIELD(3, 103, 13, 4, 13, -1, 0)
D3_UPGRADE_FIELD(3, 104, 11, 5, 11, 2, 0)
D3_UPGRADE_FIELD(1, 100, 17, 1, 17, -1, 1)
D3_UPGRADE_FIELD(1, 101, 17, 2, 17, -1, 0)
D3_UPGRADE_REQUIRED(0, 4, 5, -1)
D3_UPGRADE_FLAG(0, 0, 6)
D3_UPGRADE_FLAG(0, 5, 4)
D3_UPGRADE_ATTRIB(0x050, 80)
"""

MAIN = """
#include <cstdio>
#include <filesystem>
#include <string>
int d3_upgrade_desktop_saves(const std::filesystem::path &, std::string &);
int main(int, char ** argv) { std::string e; int n = d3_upgrade_desktop_saves(argv[1], e); std::printf("%d %s\\n", n, e.c_str()); return n < 0; }
"""


def varint(n):
    n &= (1 << 64) - 1
    out = bytearray()
    while True:
        out.append((n & 127) | (128 if n > 127 else 0))
        n >>= 7
        if not n:
            return bytes(out)


def zigzag(n):
    return (n << 1) ^ (n >> 63)


def tag(number, wire):
    return varint(number << 3 | wire)


def xor(data, encode):
    key, out = KEY, bytearray()
    for byte in data:
        out.append(byte ^ (key & 255))
        plain = byte if encode else out[-1]
        key = ((key >> 8) | (((key ^ plain) & 255) << 56)) & ((1 << 64) - 1)
    return bytes(out)


def fields(data):
    out, pos = [], 0
    while pos < len(data):
        t, pos = read_varint(data, pos)
        wire = t & 7
        if wire == 0:
            value, pos = read_varint(data, pos)
        elif wire == 2:
            size, pos = read_varint(data, pos)
            value, pos = data[pos:pos + size], pos + size
        else:
            size = 8 if wire == 1 else 4
            value, pos = int.from_bytes(data[pos:pos + size], "little"), pos + size
        out.append((t >> 3, value))
    return out


def read_varint(data, pos):
    value = shift = 0
    while True:
        value |= (data[pos] & 127) << shift
        shift += 7
        pos += 1
        if data[pos - 1] < 128:
            return value, pos


def attribute(key, value):
    return tag(100, 0) + varint(zigzag(key)) + tag(101, 0) + varint(zigzag(value))


def scalar(number, value):
    return tag(number, 0) + varint(value)


def blob(number, value):
    return tag(number, 2) + varint(len(value)) + value


@unittest.skipUnless(shutil.which("c++"), "C++ compiler unavailable")
class SaveUpgradeTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        scratch = tempfile.TemporaryDirectory()
        cls.addClassCleanup(scratch.cleanup)
        root = Path(scratch.name)
        (root / "tables.inc").write_text(TABLES)
        (root / "main.cpp").write_text(MAIN)
        cls.binary = root / "upgrade"
        subprocess.run(["c++", "-std=c++17", f'-DD3_SAVE_UPGRADE_INC="{root / "tables.inc"}"',
                        ROOT / "src/desktop/save_upgrade.cpp", root / "main.cpp", "-o", cls.binary], check=True)

    def setUp(self):
        scratch = tempfile.TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        self.save = Path(scratch.name) / "save"
        self.user = self.save / ("0123456789abcdef" * 2)
        (self.user / "heroes").mkdir(parents=True)
        self.backup = self.save / "desktop-v1-backup" / self.user.name

    def upgrade(self):
        return subprocess.run([self.binary, self.save], capture_output=True, text=True)

    def test_upgrade(self):
        user, backup = self.user, self.backup
        kept = attribute(0x050 | (-1 << 12), 70)        # level, parameter -1
        dropped = attribute(0x055, 9)                   # not saved by the console
        desktop = (tag(100, 0) + varint(zigzag(-5)) + tag(101, 2) + varint(len(kept)) + kept +
                   tag(101, 2) + varint(len(dropped)) + dropped + tag(102, 0) + varint(0b100001) +
                   tag(103, 0) + varint(3) + tag(104, 2) + varint(2) + b"hi" + tag(150, 0) + varint(1))
        (user / "account.dat").write_bytes(xor(desktop, True))
        (user / "heroes/0000000000000001.dat").write_bytes(xor(desktop, True))
        (user / "profile.dat").write_bytes(b"")
        run = self.upgrade()
        self.assertEqual(run.returncode, 0, run.stdout)
        self.assertEqual(run.stdout.split()[0], "2")   # profile.dat is no root here
        self.assertEqual(xor((backup / "account.dat").read_bytes(), False), desktop)
        for file in (user / "account.dat", user / "heroes/0000000000000001.dat"):
            console = fields(xor(file.read_bytes(), False))
            attributes = [fields(v) for n, v in console if n == 2]
            self.assertEqual(attributes, [[(1, zigzag(80 | (-1 << 12)) & 0xffffffff), (2, zigzag(70))]])
            self.assertIn((1, (-5) & 0xffffffff), console)              # sint32 -> sfixed32
            self.assertIn((3, (1 << 6) | (1 << 4)), console)              # flag bits renumbered
            self.assertIn((5, 0x40400000), console)                       # uint32 -> float 3.0
            self.assertIn((6, b"hi"), console)                            # bytes -> string
            self.assertIn((4, (1 << 64) - 1), console)                    # required, default -1
            self.assertFalse(any(n >= 100 for n, _ in console))
        # Run again: already upgraded files and the first backup are left alone.
        upgraded = (user / "account.dat").read_bytes()
        self.assertEqual(self.upgrade().returncode, 0)
        self.assertEqual((user / "account.dat").read_bytes(), upgraded)
        self.assertEqual(xor((backup / "account.dat").read_bytes(), False), desktop)

    def test_older_save_keeps_heroes_and_distinct_partitions(self):
        # The table is synthetic: names/values describe the fixture, not console metadata.
        def item(id_, square, name):
            return scalar(100, id_) + scalar(101, square) + blob(102, name)

        normal = (scalar(100, 0) + scalar(101, 2**40 + 21) + scalar(102, 845) +
                  scalar(103, 13) + blob(104, item(2**44 + 1, 831, b"normal")) +
                  blob(104, item(2**44 + 2, 2, b"gem")))
        seasonal = (scalar(100, 2) + scalar(101, 8999) + scalar(102, 410) +
                    scalar(103, 2) + blob(104, item(2**44 + 3, 74, b"seasonal")))
        originals = {
            "account.dat": blob(105, normal) + blob(105, seasonal),
            "heroes/0000000000000001.dat": scalar(106, 2**48 + 1) + blob(104, b"New Hero One"),
            "heroes/0000000000000002.dat": scalar(106, 2**48 + 2) + blob(104, b"New Hero Two"),
        }
        for name, plain in originals.items():
            (self.user / name).write_bytes(xor(plain, True))
        run = self.upgrade()
        self.assertEqual(run.returncode, 0, run.stdout)
        self.assertEqual(run.stdout.split()[0], "3")

        def decoded(name):
            return fields(xor((self.user / name).read_bytes(), False))

        partitions = [fields(v) for n, v in decoded("account.dat") if n == 7]
        self.assertEqual(
            [([(n, v) for n, v in part if n != 5], [fields(v) for n, v in part if n == 5])
             for part in partitions],
            [([(1, 0), (2, 2**40 + 21), (3, 845), (4, 13)],
              [[(1, 2**44 + 1), (2, 831), (3, b"normal")], [(1, 2**44 + 2), (2, 2), (3, b"gem")]]),
             ([(1, 2), (2, 8999), (3, 410), (4, 2)],
              [[(1, 2**44 + 3), (2, 74), (3, b"seasonal")]])])
        for index in (1, 2):
            name = f"heroes/{index:016x}.dat"
            self.assertIn((8, 2**48 + index), decoded(name))
            self.assertIn((6, (b"New Hero One", b"New Hero Two")[index - 1]), decoded(name))
        for name, plain in originals.items():
            self.assertEqual((self.backup / name).read_bytes(), xor(plain, True))

    def test_interrupted_write_resumes_without_rolling_back_backup(self):
        path = self.user / "account.dat"
        original = xor(blob(104, b"items and account"), True)
        path.write_bytes(original)
        (self.save / "desktop-v1-backup.tmp").mkdir()
        (self.save / "desktop-v1-backup.tmp" / "incomplete").write_bytes(b"stale")
        temp = path.with_suffix(".dat.upgrade.tmp")
        # An unwritable temp destination models failing before the atomic rename,
        # including on CI workers where permission changes may not deny writes.
        temp.mkdir()
        failed = self.upgrade()
        self.assertNotEqual(failed.returncode, 0, failed.stdout)
        self.assertEqual(path.read_bytes(), original)
        self.assertEqual((self.backup / "account.dat").read_bytes(), original)
        self.assertFalse((self.backup.parent / "incomplete").exists())
        temp.rmdir()
        temp.write_bytes(b"incomplete write from a previous process")
        resumed = self.upgrade()
        self.assertEqual(resumed.returncode, 0, resumed.stdout)
        self.assertFalse(temp.exists())
        self.assertIn((6, b"items and account"), fields(xor(path.read_bytes(), False)))
        self.assertEqual((self.backup / "account.dat").read_bytes(), original)

    def test_truncated_v1_is_backed_up_without_overwrite(self):
        path = self.user / "account.dat"
        for malformed in (tag(104, 2) + varint(12) + b"abc", tag(106, 0) + b"\x80"):
            with self.subTest(malformed=malformed):
                original = xor(malformed, True)
                path.write_bytes(original)
                failed = self.upgrade()
                self.assertNotEqual(failed.returncode, 0, failed.stdout)
                self.assertIn("cannot read the saved data", failed.stdout)
                self.assertEqual(path.read_bytes(), original)
                self.assertEqual((self.backup / "account.dat").read_bytes(), original)
                shutil.rmtree(self.backup.parent)


if __name__ == "__main__":
    unittest.main()
