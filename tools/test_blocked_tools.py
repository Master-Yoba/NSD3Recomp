# SPDX-License-Identifier: GPL-3.0-or-later
"""Tests for the setup's check that Windows lets the release's tools run (tools/release.py's
check_blocked, issue 466). Run from tools/: python3 -m unittest test_blocked_tools

No policy is turned on: Windows' refusal is mocked as Python reports it."""
import os
import pathlib
import sys
import tempfile
import types
import unittest
from unittest import mock

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import release  # noqa: E402


def refusal(number):
    error = OSError(22, "refused")
    error.winerror = number
    return error


class Tests(unittest.TestCase):
    def blocked(self, **k):
        with mock.patch.object(release.subprocess, "run", **k):
            return release.is_blocked("clang-23.exe")

    def test_refused_program(self):
        self.assertTrue(self.blocked(side_effect=refusal(4551)))

    def test_refused_dll(self):
        # The exit code as Python gives it, and as a signed number.
        for code in (0xC0E90002, 0xC0E90002 - (1 << 32)):
            self.assertTrue(self.blocked(return_value=types.SimpleNamespace(returncode=code)))

    def test_other_trouble_is_not_a_block(self):
        self.assertFalse(self.blocked(side_effect=refusal(193)))          # not a program
        self.assertFalse(self.blocked(side_effect=FileNotFoundError()))
        self.assertFalse(self.blocked(side_effect=release.subprocess.TimeoutExpired("clang", 60)))
        for code in (0, 1, 0xC0000135):                                   # fine, an error, a missing DLL
            self.assertFalse(self.blocked(return_value=types.SimpleNamespace(returncode=code)))

    def test_message_names_the_cause(self):
        with mock.patch.object(release, "smart_app_control", return_value=True):
            self.assertIn("Smart App Control blocked clang-23.exe", release.blocked_message("clang-23.exe"))
        with mock.patch.object(release, "smart_app_control", return_value=False):
            text = release.blocked_message("clang-23.exe")
            self.assertIn("Application Control policy", text)
            self.assertNotIn("Smart App Control", text)

    @unittest.skipUnless(os.name == "nt", "Windows only")
    def test_setup_stops_at_the_compiler(self):
        toolchain = pathlib.Path(tempfile.mkdtemp())
        (toolchain / "llvm-mingw" / "bin").mkdir(parents=True)
        for name in ("clang-23.exe", "clang-format.exe", "clang.exe"):
            (toolchain / "llvm-mingw" / "bin" / name).touch()
        started = []

        def run(command, **k):
            started.append(pathlib.Path(command[0]).name)
            raise refusal(4551)

        with mock.patch.object(release, "TOOLCHAIN", toolchain), mock.patch.object(release, "IN_RELEASE", True), \
                mock.patch.object(release.subprocess, "run", run):
            with self.assertRaisesRegex(release.Stop, r"clang-23\.exe"):
                release.check_blocked()
        self.assertEqual(started, ["clang-23.exe"])


if __name__ == "__main__":
    unittest.main()
