#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Offline catalog tests using invented listings and Cara's counter fixture."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import retro_3ds_lookup as tool

HASH = "cfb14ac6e6cf6f652878de17036ebacc"
PROBE = {"console_id": 62, "memory_regions": 0, "game_hash": HASH}
ROW = {"ID": 1, "Title": "Counter", "ConsoleID": 62, "NumAchievements": 0,
       "Hashes": ["a" * 32, HASH.upper()]}


class LookupTests(unittest.TestCase):
    def test_same_listing_twice(self):
        result = tool.lookup([ROW, ROW], PROBE)
        self.assertEqual(result["status"], "matched")
        self.assertEqual(result["matches"], [{"id": 1, "title": "Counter", "achievements": 0,
                                             "url": "https://retroachievements.org/game/1"}])

    def test_multiple_games(self):
        result = tool.lookup([dict(ROW, ID=2, NumAchievements=None), ROW], PROBE)
        self.assertEqual(result["status"], "ambiguous")
        self.assertEqual([m["achievements"] for m in result["matches"]], [0, None])

    def test_incomplete(self):
        self.assertEqual(tool.lookup([], PROBE)["status"], "no_hashes")
        self.assertEqual(tool.lookup([{"ConsoleID": 62}], PROBE)["status"], "no_hashes")
        result = tool.lookup([dict(ROW, Hashes=[]), dict(ROW, Hashes=["a"*32])], PROBE)
        self.assertEqual(result, {"status": "not_in_export", "rows_without_hashes": 1, "matches": []})

    def test_invalid(self):
        for rows in (None, {}, [dict(ROW, ConsoleID=18)], [dict(ROW, Hashes=HASH)],
                     [dict(ROW, Hashes=[HASH, "bad"])], [ROW, dict(ROW, NumAchievements=1)],
                     [dict(ROW, ID=True)], [dict(ROW, NumAchievements=False)]):
            with self.assertRaises(ValueError):
                tool.lookup(rows, PROBE)
        for probe in (dict(PROBE, console_id=18), dict(PROBE, game_hash=HASH+"0"), {}):
            with self.assertRaises(ValueError):
                tool.lookup([ROW], probe)

    def test_cli(self):
        with tempfile.TemporaryDirectory() as root:
            catalog = Path(root) / "catalog.json"
            catalog.write_text(json.dumps([ROW]))
            cmd = [sys.executable, tool.__file__, catalog]
            result = subprocess.check_output(cmd, input=json.dumps(PROBE), text=True)
            self.assertEqual(json.loads(result)["status"], "matched")
            self.assertNotIn(HASH, result)
            broken = subprocess.run(cmd, input="{", text=True, capture_output=True)
            self.assertEqual(broken.returncode, 2)
            self.assertFalse(broken.stdout)


if __name__ == "__main__":
    unittest.main()
