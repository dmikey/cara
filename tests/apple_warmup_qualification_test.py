"""The automatic profile importer must reject mismatched gameplay evidence."""
import copy
import json
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from qualify_apple_warmup import qualify


def capture(folder, predictive):
    folder.mkdir()
    plan = {"CARA_IOS_PREDICTIVE_GLES": "1" if predictive else "0",
            "CARA_PROFILE_NO_ADAPTIVE_PRESENTATION": "1", "CARA_IOS_PIPELINE_CACHE": "1"}
    status = {"result_code": 0, "frames": 960, "guest_cpu_percent": 100,
              "maximum_speed_percent": 100, "paced": True, "adaptive_guest_cpu": False,
              "gpu_backend": "native_gles3", "host_presentation_coalesced": 0,
              "factor_3d_percent": 0, "internal_resolution_scale": 1,
              "software_renderer": False, "cpu_backend": "fastinterp",
              "host_presentation_submissions": 960, "new_3ds": False,
              "rom_filename": "Dark Moon.3ds", "presentation_mode": "mono_left_top",
              "title_id": 0x0004000000055F00}
    slices = {"mean_ms": 16.73, "p99_ms": 27.7, "worst_ms": 46.9,
              "process_cpu_ms": 11.0}
    if predictive:
        slices["mean_ms"] = 16.72
    frame = {"layout": {"gl_error": 0}, "panels": {
        "top": {"sha256": "a" * 64}, "bottom": {"sha256": "b" * 64}}}
    result = {"status": status, "runtime": {"engine_build_fingerprint": "c" * 64},
              "guest_ledger": {"ticks": 100},
              "lcds": {"600": copy.deepcopy(frame), "960": copy.deepcopy(frame)},
              "slices": {"1-960": slices}}
    (folder / "data").mkdir()
    (folder / "PLAN.json").write_text(json.dumps(plan))
    (folder / "RESULT.json").write_text(json.dumps(result))
    (folder / "details.json").write_text(json.dumps({"result": {
        "hardwareProperties": {"productType": "iPad16,3"},
        "deviceProperties": {"osBuildUpdate": "24C69"}}}))
    marker = 0.100 if predictive else 0.120
    (folder / "data/emulator.log").write_text(
        f"[{marker}] PICA command options\n" +
        ("GLES prediction: 1 linked, 1 candidates, 0 late\n" if predictive
         else "Cara iOS prewarm: 1 restored\n"))


class QualificationTest(unittest.TestCase):
    def setUp(self):
        self.directory = tempfile.TemporaryDirectory()
        root = Path(self.directory.name)
        self.paths = [root / str(i) for i in range(4)]
        for index, path in enumerate(self.paths):
            capture(path, index % 2 == 1)

    def tearDown(self):
        self.directory.cleanup()

    def change(self, index, file, update):
        path = self.paths[index] / file
        data = json.loads(path.read_text())
        update(data)
        path.write_text(json.dumps(data))

    def test_exact_matched_pairs_qualify(self):
        self.assertIn('"iPad16,3"', qualify(self.paths))

    def test_other_backend_or_frame_skip_rejected(self):
        for field, value in (("gpu_backend", "native_metal"),
                             ("host_presentation_coalesced", 1),
                             ("factor_3d_percent", 50)):
            with self.subTest(field=field):
                self.change(1, "RESULT.json", lambda row: row["status"].__setitem__(field, value))
                with self.assertRaises(ValueError):
                    qualify(self.paths)
                self.change(1, "RESULT.json", lambda row: row["status"].__setitem__(field, 0 if field != "gpu_backend" else "native_gles3"))

    def test_mismatched_game_or_lcd_rejected(self):
        self.change(1, "RESULT.json", lambda row: row["status"].__setitem__("rom_filename", "Different revision.3ds"))
        with self.assertRaises(ValueError):
            qualify(self.paths)
        self.change(1, "RESULT.json", lambda row: row["status"].__setitem__("rom_filename", "Dark Moon.3ds"))
        self.change(1, "RESULT.json", lambda row: row["lcds"]["960"]["panels"]["bottom"].__setitem__("sha256", "d" * 64))
        with self.assertRaises(ValueError):
            qualify(self.paths)

    def test_os_driver_change_rejected(self):
        self.change(1, "details.json", lambda row: row["result"]["deviceProperties"].__setitem__("osBuildUpdate", "NewDriver"))
        with self.assertRaises(ValueError):
            qualify(self.paths)


if __name__ == "__main__":
    unittest.main()
