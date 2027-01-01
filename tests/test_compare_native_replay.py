import csv
import json
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

from tools.compare_native_replay import compare, diagnose_jit, FIELDS


class NativeReplayTest(unittest.TestCase):
    def setUp(self):
        tmp = TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.a, self.b = [Path(tmp.name) / tag for tag in ("before", "after")]
        self.layout = dict(drawable_width=2, drawable_height=2, top_screen_height=1,
                           bottom_screen_height=1, top_screen_width=2, bottom_screen_width=1)
        self.settings = dict(presentation=self.layout, use_cpu_jit=False, use_frame_limit=True,
                             guest_cpu_percent=100, maximum_speed_percent=100, frame_limit=100,
                             diagnostic_clock=dict(timers=[dict(core=i, effective_percent=100)
                                                           for i in range(4)]))
        for folder in (self.a, self.b):
            (folder / "config").mkdir(parents=True)
            (folder / "config/sdl2-config.ini").write_text("adaptive_frame_skip=false\n")
            (folder / "native-settings.json").write_text(json.dumps(self.settings))
            (folder / "native-benchmark-after-profile.json").write_text(
                '{"guest_cpu_effective_percent":100}')
            (folder / "native-shutdown-status.json").write_text(
                '{"core_closed":true,"powered_on":false,"shutdown_failed":false}')
            (folder / "native-frame-3.rgba").write_bytes(bytes(range(16)))
            (folder / "inputs.txt").write_text("1 down A\n")
            self.rows = [[i, 16000000, i*1000000, i*2000000, i*10, i, i] + [0]*10
                         for i in range(5)]
            self.write(folder)

    def write(self, folder):
        with (folder / "native-replay-ledger.csv").open("w", newline="") as stream:
            csv.writer(stream).writerows([FIELDS] + self.rows)

    def check(self):
        return compare(self.a, self.b, 3, [3], warmup=1)

    def parity_fixture(self):
        for folder, jit in ((self.a, True), (self.b, False)):
            cores = [dict(core=i, backend="non-FastInterp override") if jit
                     else dict(core=i, cache_entries=32768) for i in range(4)]
            settings = dict(self.settings, use_cpu_jit=jit, use_shader_jit=False, cores=cores,
                            cpu_environment={"CARA_CPU_BACKEND": "jit" if jit else "fastinterp"})
            (folder / "native-settings.json").write_text(json.dumps(settings))
            self.rows[0][6] = 0
            self.write(folder)

    def test_guest_pcm_chunk_and_channel(self):
        clocks = self.clock_fixture()
        a, b = self.a / "guest.pcm", self.b / "guest.pcm"
        a.write_bytes(bytes(65536) + bytes.fromhex("0080ff7f 00000000"))
        b.write_bytes(a.read_bytes())
        self.assertTrue(diagnose_jit(self.a, self.b, 3, [3], clocks, [a, b])["matched"])
        b.write_bytes(bytes(65536) + bytes.fromhex("00800080 ff7fff7f"))
        result = diagnose_jit(self.a, self.b, 3, [3], clocks, [a, b])
        self.assertFalse(result["matched"])
        self.assertEqual(result["guest_pcm"], dict(reference_frames=16386, candidate_frames=16386,
                         differing_frames=2, unmatched_frames=0, first_frame=16384, first_channel="right"))
        b.write_bytes(a.read_bytes())
        clocks[1].write_text(clocks[1].read_text().replace("2,13,", "2,12,"))
        self.assertFalse(diagnose_jit(self.a, self.b, 3, [3], clocks, [a, b])["matched"])

    def test_guest_pcm_trailing_frames(self):
        self.parity_fixture()
        a, b = self.a / "guest.pcm", self.b / "guest.pcm"
        a.write_bytes(bytes(8))
        b.write_bytes(bytes(4))
        for paths in ([a, b], [b, a]):
            result = diagnose_jit(self.a, self.b, 3, [3], guest_pcm=paths)
            self.assertFalse(result["matched"])
            self.assertEqual(result["guest_pcm"]["unmatched_frames"], 1)
            self.assertEqual(result["guest_pcm"]["first_frame"], 1)
            self.assertIsNone(result["guest_pcm"]["first_channel"])

    def test_guest_pcm_invalid(self):
        self.parity_fixture()
        a, b = self.a / "guest.pcm", self.b / "guest.pcm"
        a.write_bytes(bytes(4))
        with self.assertRaisesRegex(ValueError, "distinct"):
            diagnose_jit(self.a, self.b, 3, [3], guest_pcm=[a, a])
        for n in (0, 1, 5, 6, 7):
            b.write_bytes(bytes(n))
            with self.assertRaisesRegex(ValueError, "stereo"):
                diagnose_jit(self.a, self.b, 3, [3], guest_pcm=[a, b])

    def clock_fixture(self):
        self.parity_fixture()
        paths = [p / "clock.csv" for p in (self.a, self.b)]
        for path in paths:
            path.write_text("seq,tick,core,thread,svc_pc,resume_pc,lr,thumb\n"
                            "1,10,0,1,00000010,00000014,00000020,0\n"
                            "2,13,1,2,00000018,0000001a,00000021,1\n#end,2\n")
        return paths

    def test_clock_reads_gate_matching_frames(self):
        a, b = self.clock_fixture()
        self.assertTrue(diagnose_jit(self.a, self.b, 3, [3], [a, b])["matched"])
        b.write_text(b.read_text().replace("2,13,", "2,14,"))
        result = diagnose_jit(self.a, self.b, 3, [3], [a, b])
        self.assertFalse(result["matched"])
        self.assertEqual(result["clock_reads"],
                         dict(equal_rows=1, first=2, caller=0, tick=1, unmatched=0))

    def test_clock_identity_and_length(self):
        a, b = self.clock_fixture()
        lines = a.read_text().splitlines()
        b.write_text(lines[0] + "\n" + lines[1].replace("00000020", "00000024") + "\n#end,1\n")
        result = diagnose_jit(self.a, self.b, 3, [3], [a, b])
        self.assertFalse(result["matched"])
        self.assertEqual(result["clock_reads"],
                         dict(equal_rows=0, first=1, caller=1, tick=0, unmatched=1))

    def test_clock_trace_validation(self):
        a, b = self.clock_fixture()
        text = a.read_text()
        with self.assertRaisesRegex(ValueError, "distinct"):
            diagnose_jit(self.a, self.b, 3, [3], [a, a])
        for bad in (text.replace("2,13", "1,13"), text.replace("#end,2", "#end,3"),
                    text.split("#end")[0], text + "#end,2\n", text.replace("seq", "id"),
                    text.replace("00000021", "000000zz"), text.splitlines()[0] + "\n#end,0\n"):
            b.write_text(bad)
            with self.assertRaises(ValueError):
                diagnose_jit(self.a, self.b, 3, [3], [a, b])

    def test_jit_is_parity_only(self):
        self.parity_fixture()
        with self.assertRaisesRegex(ValueError, "CaraInterp"):
            self.check()
        result = diagnose_jit(self.a, self.b, 3, [3])
        self.assertTrue(result["matched"])
        self.assertNotIn("candidate", result)
        for row in self.rows[2:]:
            row[6] += 3
        self.rows[1][4] += 1
        self.rows[3][16] += 4
        self.write(self.b)
        result = diagnose_jit(self.a, self.b, 3, [3])
        self.assertFalse(result["matched"])
        self.assertEqual(result["graphics_per_refresh"], dict(count=1, first=2))
        self.assertEqual(result["ledger"], dict(count=4, first=1))
        self.assertEqual(result["ticks"], dict(count=1, first=1))
        self.assertEqual(result["pcs"], dict(count=1, first=3))

    def test_jit_rgba_and_counters(self):
        self.parity_fixture()
        (self.b / "native-frame-3.rgba").write_bytes(bytes(range(15)) + b"X")
        result = diagnose_jit(self.a, self.b, 3, [3])
        self.assertFalse(result["matched"])
        self.assertEqual(result["lcd"], [dict(refresh=3, first_half_equal=True, second_half_equal=False)])
        self.rows[3][6] = 0
        self.write(self.b)
        with self.assertRaisesRegex(ValueError, "decreased"):
            diagnose_jit(self.a, self.b, 3, [3])

    def test_jit_mixed_cores(self):
        self.parity_fixture()
        path = self.a / "native-settings.json"
        settings = json.loads(path.read_text())
        settings["cores"][3] = dict(core=3, cache_entries=32768)
        path.write_text(json.dumps(settings))
        with self.assertRaisesRegex(ValueError, "unexpected JIT core"):
            diagnose_jit(self.a, self.b, 3, [3])

    def test_counter_windows(self):
        fields = ("refresh,pid,flavor,timebase_numer,timebase_denom,user_ticks,system_ticks,"
                  "user_p_ticks,system_p_ticks,cycles,instructions,interrupt_wakeups")
        start = "0,5,6,125,3,10,20,7,17,300,600,5"
        last = "3,5,6,125,3,20,30,15,25,600,1200,8"
        for root in self.a, self.b:
            path = root / "native-replay-task-counters.csv"
            path.write_text("\n".join([fields, start, last]))

        def check():
            return compare(self.a, self.b, 3, [3], warmup=1, task_counters=True)

        self.assertEqual(check()["candidate"]["task_counters"], [
            dict(first=1, last=3, cycles_per_refresh=100, instructions_per_refresh=200,
                 performance_core_tick_percent=80, interrupt_wakeups=3)])
        path.write_text("\n".join([fields, start, last]).replace(",5,6,", ",5,7,"))
        with self.assertRaisesRegex(ValueError, "counter sources differ"):
            check()
        for bad in [last.replace("3,5,", "2,5,"), last.replace("3,5,", "3,9,"),
                    last.replace("600,1200", "200,1200"), last.replace("15,25", "20,30"),
                    last.replace("3,5,", "0,5,")]:
            path.write_text("\n".join([fields, start, bad]))
            with self.assertRaises(ValueError):
                check()

    def test_host_time_can_change(self):
        self.rows[2][1] = 21000000
        self.rows[-1][1] = 90000000
        self.write(self.b)
        result = self.check()
        self.assertEqual(result["candidate"]["peak_ms"], 21)
        self.assertEqual(result["candidate"]["over_20_ms"], 1)
        self.assertEqual(result["reference"]["process_ms"], 2)

    def test_cpu_at_wall_peak_excludes_warmup_and_final_boundary(self):
        for i, (wall, owner, process) in enumerate(
                [(0, 0, 0), (65, 40, 50), (31, 2, 9), (19, 15, 17), (80, 60, 70)]):
            self.rows[i][1] = wall * 1000000
            for j, delta in ((2, owner), (3, process)):
                self.rows[i][j] = (self.rows[i-1][j] if i else 0) + delta * 1000000
        self.write(self.b)
        stats = self.check()["candidate"]
        self.assertEqual(stats["peak_refresh"], 2)
        self.assertEqual(stats["owner_at_wall_peak_ms"], 2)
        self.assertEqual(stats["process_at_wall_peak_ms"], 9)
        self.assertEqual(stats["owner_p99_ms"], 15)
        self.assertEqual(stats["process_p99_ms"], 17)
        self.assertEqual(stats["owner_ms"], 8.5)

    def test_all_guest_columns_and_last_boundary(self):
        for j in range(4, len(FIELDS)):
            self.rows[-1][j] += 1
            self.write(self.b)
            with self.subTest(field=FIELDS[j]), self.assertRaises(ValueError):
                self.check()
            self.rows[-1][j] -= 1
        self.rows.pop()
        self.write(self.b)
        with self.assertRaisesRegex(ValueError, "missing"):
            self.check()

    def test_lcds_and_truncation(self):
        for pos in (0, 15, None):
            image = bytearray(range(16))
            if pos is None:
                image.pop()
            else:
                image[pos] ^= 1
            (self.b / "native-frame-3.rgba").write_bytes(image)
            with self.assertRaises(ValueError):
                self.check()

    def test_equal_invalid_clocks(self):
        self.settings["diagnostic_clock"]["timers"][3]["effective_percent"] = 99
        for folder in (self.a, self.b):
            (folder / "native-settings.json").write_text(json.dumps(self.settings))
        with self.assertRaisesRegex(ValueError, "timer"):
            self.check()

    def test_input_and_skip(self):
        (self.b / "inputs.txt").write_text("2 down A\n")
        with self.assertRaisesRegex(ValueError, "script"):
            self.check()
        (self.b / "config/sdl2-config.ini").write_text("adaptive_frame_skip=true\n")
        with self.assertRaisesRegex(ValueError, "frame skip"):
            self.check()
