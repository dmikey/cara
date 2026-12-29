# SPDX-License-Identifier: GPL-2.0-or-later
import unittest

from tools.release_notes import notes


class ReleaseNotes(unittest.TestCase):
    SAMPLE = "# Cara\n\n## Latest changes\n\n### Games\n- New feature\n\n## 0.1.1\n- Older fix\n"

    def test_preview(self):
        body = notes(self.SAMPLE)
        self.assertIn("### Games\n- New feature", body)
        self.assertNotIn("Older fix", body)

    def test_tag(self):
        for tag in ("0.1.1", "v0.1.1"):
            body = notes(self.SAMPLE, tag)
            self.assertIn("Older fix", body)
            self.assertNotIn("New feature", body)

    def test_missing_entry(self):
        for tag in ("0.1.10", "v0.1.2", "main", "v", "v0.1.1\n"):
            with self.subTest(tag=tag), self.assertRaises(ValueError):
                notes(self.SAMPLE, tag)

    def test_empty_entry(self):
        for body in ("", "### Fixes", "<!--\n- pending\n-->", "- "):
            with self.subTest(body=body), self.assertRaises(ValueError):
                notes("## Latest changes\n" + body + "\n## 0.1.1\n- Other fix\n")

    def test_ambiguous_version(self):
        with self.assertRaises(ValueError):
            notes(self.SAMPLE + "\n## 0.1.1\n- Another fix\n", "v0.1.1")
