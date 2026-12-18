# SPDX-License-Identifier: GPL-3.0-or-later
"""Compile real shared-stash hooks with synthetic game API stand-ins, without game data."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
FIXTURE = ROOT / "tools/fixtures/shared_stash"
HEADERS = (
    "X/Common/ActorInventory.h", "X/Common/Items.h", "X/Common/Partition.h",
    "X/Common/Attributes/FastAttribConstantsSwig.h",
    "X/Common/Attributes/FastAttributeStructs.h",
    "X/Common/Protobuf/Account.pb.h", "X/Common/Protobuf/Items.pb.h",
    "X/Common/Protobuf/AttributeSerializer.pb.h",
    "X/Client/Console/GamerProfile.h", "X/Client/Console/Online.h",
)


@unittest.skipUnless(shutil.which("c++"), "C++ compiler unavailable")
class SharedStashTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        scratch = tempfile.TemporaryDirectory()
        cls.addClassCleanup(scratch.cleanup)
        root = Path(scratch.name)
        for name in HEADERS:
            header = root / name
            header.parent.mkdir(parents=True, exist_ok=True)
            header.write_text('#include "fake_game.h"\n')
        cls.binary = root / "shared-stash"
        subprocess.run(["c++", "-std=c++17", "-Werror", "-Wall", "-Wextra", "-I", root, "-I", FIXTURE,
                        ROOT / "src/mods/shared_stash.cpp", FIXTURE / "main.cpp",
                        "-o", cls.binary], check=True)

    def check_case(self, case):
        run = subprocess.run([self.binary, case], capture_output=True, text=True, timeout=15)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)

    def test_full_stash_keeps_seasonal_items_until_room_opens(self):
        self.check_case("full")

    def test_menu_merge_save_snapshot_and_party_round_trip(self):
        self.check_case("round-trip")

    def test_off_unloaded_and_hardcore_paths(self):
        self.check_case("guards")


if __name__ == "__main__":
    unittest.main()
