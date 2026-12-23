# SPDX-License-Identifier: GPL-3.0-or-later
"""Interrupt the real desktop save-file writer without game data or a game build."""
import os
from pathlib import Path
import shutil
import signal
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
UID = "00000000000000020000000000000001"
ACCOUNT = "gold=100;stash=Amber"
PROFILE = "profile=original"
HERO = "hero=old;inventory=Sword"


@unittest.skipUnless(os.name == "posix" and shutil.which("c++"), "POSIX C++ compiler unavailable")
class OrdinarySaveTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        scratch = tempfile.TemporaryDirectory()
        cls.addClassCleanup(scratch.cleanup)
        cls.binary = Path(scratch.name) / "ordinary-save"
        subprocess.run([
            "c++", "-std=c++17", "-pthread", "-I", ROOT / "src",
            '-DD3_DEFAULT_GAME_DIR=""', '-DD3_DEFAULT_SAVE_DIR=""',
            ROOT / "tools/test_ordinary_save.cpp", ROOT / "src/nn/fs/fs.cpp",
            ROOT / "src/host/pack.cpp", ROOT / "src/host/zar.cpp", "-o", cls.binary,
        ], check=True)

    def setUp(self):
        scratch = tempfile.TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        root = Path(scratch.name)
        self.env = os.environ | {"D3_SAVE_DIR": str(root / "save"), "D3_GAME_DIR": str(root / "game")}
        self.profile = root / "save" / UID
        self.run_tool("seed")

    def run_tool(self, mode, expected=0):
        try:
            result = subprocess.run([self.binary, mode], env=self.env, capture_output=True, text=True, timeout=30)
        except subprocess.TimeoutExpired:
            self.fail(f"ordinary-save {mode} did not finish in 30 seconds")
        self.assertEqual(result.returncode, expected, result.stderr)
        return result.stdout.splitlines()

    def staged(self):
        return list(self.profile.glob(".d3-save-stage-*"))

    def test_complete_writes_replace_the_old_files(self):
        self.run_tool("success")
        self.assertEqual(self.run_tool("reload"), ["gold=50;stash=Sword", "profile=new", "hero=new;inventory=Amber"])
        self.assertFalse(self.staged())

    def test_interrupted_hero_keeps_old_file_but_not_a_group_transaction(self):
        self.run_tool("interrupt", -signal.SIGXFSZ)
        self.assertEqual(self.run_tool("reload"), ["gold=50;stash=Sword", PROFILE, HERO])
        abandoned = self.staged()
        self.assertEqual(len(abandoned), 1)
        self.assertEqual(abandoned[0].stat().st_size, 16)
        self.assertEqual(len(list((self.profile / "heroes").iterdir())), 1)
        self.run_tool("success")
        self.assertEqual(self.run_tool("reload")[-1], "hero=new;inventory=Amber")

    def test_partial_write_error_keeps_old_file_and_discards_staging(self):
        self.run_tool("write-error")
        self.assertEqual(self.run_tool("reload"), [ACCOUNT, PROFILE, HERO])
        self.assertFalse(self.staged())

    def test_failed_replace_keeps_destination_directory(self):
        self.run_tool("rename-error")
        self.assertEqual(self.run_tool("reload"), [ACCOUNT, PROFILE, HERO])
        self.assertFalse(self.staged())


if __name__ == "__main__":
    unittest.main()
