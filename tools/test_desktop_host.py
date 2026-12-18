# SPDX-License-Identifier: GPL-3.0-or-later
"""Build a stand-alone host entry point and check the desktop save isolation gate."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

from test_save_upgrade import TABLES, fields, tag, varint, xor

ROOT = Path(__file__).resolve().parents[1]


class DesktopHostTest(unittest.TestCase):
    @unittest.skipUnless(shutil.which("c++"), "C++ compiler unavailable")
    def test_save_isolation(self):
        with tempfile.TemporaryDirectory() as scratch:
            root = Path(scratch)
            game = root / "game"
            (game / "romfs").mkdir(parents=True)
            (game / "romfs/test.txt").write_text("synthetic directory placeholder")
            save, binary = root / "save", root / "host-test"
            subprocess.run(["c++", "-std=c++17", "-DD3_NO_SWITCH",
                            f'-DD3_DEFAULT_GAME_DIR="{game}"', f'-DD3_DEFAULT_SAVE_DIR="{save}"',
                            ROOT / "src/host/main.cpp", "-o", binary], check=True)
            env = {k: v for k, v in os.environ.items() if k not in {"D3_GAME_DIR", "D3_SAVE_DIR"}}

            def run(**overrides):
                return subprocess.run([binary], env=env | overrides, capture_output=True, text=True)

            self.assertEqual(run().returncode, 0)
            self.assertEqual((save / ".desktop-save-v1").read_text(), "NSD3Recomp Desktop Save v1\n")
            self.assertEqual(run().returncode, 0)
            existing = root / "existing"
            existing.mkdir()
            (existing / "saved-hero.dat").write_text("do not touch")
            refused = run(D3_SAVE_DIR=str(existing))
            self.assertEqual(refused.returncode, 1)
            self.assertIn("will not open", refused.stderr)
            self.assertEqual((existing / "saved-hero.dat").read_text(), "do not touch")
            self.assertFalse((existing / ".desktop-save-v1").exists())
            (game / "exefs").mkdir()
            (game / "exefs/main").touch()
            self.assertIn("not a Switch game root", run().stderr)

    @unittest.skipUnless(shutil.which("c++"), "C++ compiler unavailable")
    def test_interrupted_version_marker_can_resume(self):
        with tempfile.TemporaryDirectory() as scratch:
            root = Path(scratch)
            game = root / "game"
            (game / "romfs").mkdir(parents=True)
            (game / "romfs/test.txt").write_text("synthetic directory placeholder")
            save = root / "save"
            user = save / ("0123456789abcdef" * 2)
            user.mkdir(parents=True)
            account = user / "account.dat"
            original = xor(tag(104, 2) + varint(3) + b"one", True)
            account.write_bytes(original)
            marker = save / ".desktop-save-v1"
            marker.write_text("NSD3Recomp Desktop Save v1\n")
            temp = save / ".desktop-save-v1.upgrade.tmp"
            temp.mkdir()  # Fail the staging write after converting the files.
            tables = root / "tables.inc"
            tables.write_text(TABLES)
            binary = root / "host-test"
            subprocess.run(["c++", "-std=c++17", "-DD3_NO_SWITCH", "-DD3_CONSOLE_FORMATS",
                            f'-DD3_DEFAULT_GAME_DIR="{game}"', f'-DD3_DEFAULT_SAVE_DIR="{save}"',
                            f'-DD3_SAVE_UPGRADE_INC="{tables}"', ROOT / "src/host/main.cpp",
                            ROOT / "src/desktop/save_upgrade.cpp", "-o", binary], check=True)
            env = {k: v for k, v in os.environ.items()
                   if k not in {"D3_GAME_DIR", "D3_SAVE_DIR", "D3_SNO_DIR"}}

            def run():
                return subprocess.run([binary], env=env, capture_output=True, text=True)

            failed = run()
            self.assertEqual(failed.returncode, 1, failed.stderr)
            self.assertIn("Could not update the desktop save version", failed.stderr)
            self.assertEqual(marker.read_text(), "NSD3Recomp Desktop Save v1\n")
            upgraded = account.read_bytes()
            self.assertIn((6, b"one"), fields(xor(upgraded, False)))
            backup = save / "desktop-v1-backup" / user.name / account.name
            self.assertEqual(backup.read_bytes(), original)
            temp.rmdir()
            temp.write_text("partly written version")
            resumed = run()
            self.assertEqual(resumed.returncode, 0, resumed.stderr)
            self.assertEqual(marker.read_text(), "NSD3Recomp Desktop Save v2\n")
            self.assertFalse(temp.exists())
            self.assertEqual(account.read_bytes(), upgraded)
            self.assertEqual(backup.read_bytes(), original)


if __name__ == "__main__":
    unittest.main()
