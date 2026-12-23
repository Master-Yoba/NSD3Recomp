#!/usr/bin/env python3
"""The Windows compiler launcher's rewriting of preprocessed text (tools/lp64_launcher.py)."""
import unittest

import lp64_launcher as lp64


class Markers(unittest.TestCase):
    def test_octal_letters_in_a_path_become_letters(self):
        line = '# 1 "D:\\\\Jo\\303\\243o \\342\\200\\223\\\\a.cpp" 1\n'
        self.assertEqual(lp64.rewrite(line), '# 1 "D:\\\\João –\\\\a.cpp" 1\n')

    def test_a_folder_named_with_digits_is_not_an_escape(self):
        line = '# 1 "D:\\\\303\\\\251\\\\a.cpp" 1\n'
        self.assertEqual(lp64.rewrite(line), line)

    def test_strings_in_the_code_keep_their_escapes(self):
        line = 'const char * s = "\\303\\251";\n'
        self.assertEqual(lp64.rewrite(line), line)

    def test_only_the_projects_own_long_is_widened(self):
        source = '# 1 "a.cpp"\nlong a = 1L;\n# 1 "windows.h" 1 3\nlong b = 1L;\n'
        self.assertEqual(lp64.rewrite(source),
                         '# 1 "a.cpp"\nlong long a = 1LL;\n# 1 "windows.h" 1 3\nlong b = 1L;\n')


if __name__ == '__main__':
    unittest.main()
