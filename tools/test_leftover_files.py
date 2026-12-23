# SPDX-License-Identifier: GPL-3.0-or-later
"""Tests for a release unpacked over an older one (tools/release.py's clear_leftovers and
tools/release/make_release.py's list_source, issue 523). Run from tools/:
python3 -m unittest test_leftover_files"""
import os
import pathlib
import sys
import tempfile
import unittest
from unittest import mock

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "release"))
import release  # noqa: E402
import make_release  # noqa: E402


class Tests(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.src = pathlib.Path(folder.name, "src")
        for name in ("recomp/CMakeLists.txt", "recomp/src/kept.cpp", "recomp/tools/release.py", "decomp/src/X/Kept.cpp"):
            self.write(name)
        make_release.list_source(self.src)

    def write(self, name):
        path = self.src / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(name)

    def files(self):
        return sorted(p.relative_to(self.src).as_posix() for p in self.src.rglob("*") if p.is_file())

    def test_a_clean_release_is_left_alone(self):
        before = self.files()
        release.clear_leftovers(self.src)
        self.assertEqual(self.files(), before)

    def test_leftovers_are_moved_not_deleted(self):
        before = self.files()
        for name in ("decomp/src/X/sub_1.cpp", "recomp/src/mods/old.cpp"):
            self.write(name)
        for _ in range(2):   # and again, with the folder already there
            release.clear_leftovers(self.src)
            self.assertEqual(self.files(), sorted(before + ["old-files/decomp/src/X/sub_1.cpp",
                                                            "old-files/recomp/src/mods/old.cpp"]))
            self.write("decomp/src/X/sub_1.cpp")

    def test_pythons_cache_stays(self):
        self.write("recomp/tools/__pycache__/mods.cpython-313.pyc")
        before = self.files()
        release.clear_leftovers(self.src)
        self.assertEqual(self.files(), before)

    def test_folders_the_release_has_none_of_stay(self):
        self.write("recomp/save/hero.sav")
        self.write("recomp/mine.txt")
        before = self.files()
        release.clear_leftovers(self.src)
        self.assertEqual(self.files(), before)

    def test_no_list_or_a_damaged_one_moves_nothing(self):
        self.write("decomp/src/X/sub_1.cpp")
        for text in (None, "", "recomp/CMakeLists.txt\n"):
            (self.src / "files.txt").unlink(missing_ok=True)
            if text is not None:
                (self.src / "files.txt").write_text(text)
            release.clear_leftovers(self.src)
            self.assertTrue((self.src / "decomp/src/X/sub_1.cpp").exists())

    def test_names_differing_in_case(self):
        (self.src / "files.txt").write_text("recomp/CMakeLists.txt\nrecomp/tools/Release.py\ndecomp/src/X/Kept.cpp\n")
        for host, stays in (("windows", True), ("macos", True), ("linux", False)):
            with mock.patch.object(release.mp, "HOST", host):
                release.clear_leftovers(self.src)
            self.assertEqual((self.src / "recomp/tools/release.py").exists(), stays, host)

    def test_a_checkout_does_nothing(self):
        with mock.patch.object(release, "IN_RELEASE", False):
            release.clear_leftovers()


if __name__ == "__main__":
    unittest.main()
