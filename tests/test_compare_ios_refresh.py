"""Regression checks for the iOS refresh comparison tool."""
import json
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

from tools.compare_ios_refresh import compare, summarize


def write(path, value):
    path.write_text(json.dumps(value))


class RefreshTest(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.a, self.b = [Path(temp.name)/side for side in ('a','b')]
        for root in (self.a, self.b):
            d = root/'data'
            (d/'parity-2').mkdir(parents=True)
            write(root/'PLAN.json', dict(CARA_BENCHMARK_FRAMES='4', CARA_CPU_BACKEND='fastinterp',
                CARA_PROFILE_GUEST_CPU_PERCENT='100', CARA_MAX_SPEED_PERCENT='100',
                CARA_ADAPTIVE_GUEST_CPU='0', CARA_PROFILE_NO_ADAPTIVE_PRESENTATION='1',
                CARA_BENCHMARK_CAPTURE='1', CARA_BENCHMARK_AUDIO='1',
                CARA_BENCHMARK_INPUT_LOCK='1', CARA_PACED_BENCHMARK='1',
                CARA_GLES_PARITY_START='2', CARA_GLES_PARITY_COUNT='1', CARA_REFRESH_TIMING='1'))
            write(d/'benchmark-status.json', dict(target_frames=4, frames=4, title_id=1,
                cpu_backend='fastinterp', gpu_backend='native_gles3', jit=False,
                software_renderer=False, paced=True, adaptive_guest_cpu=False,
                bounded_frame_pacing=True, host_presentation_paced=True, new_3ds=False,
                factor_3d_percent=0, host_presentation_clock='ios_display_link_60',
                guest_cpu_percent=100, maximum_speed_percent=100, host_presentation_submissions=4,
                result_code=0, paused_seconds=0, host_presentation_coalesced=0, elapsed_seconds=.08,
                gpu_vertex_draws=4, gpu_vertices=12, cpu_vertex_draws=0, internal_resolution_scale=1,
                presentation_mode='mono_left_top'))
            write(d/'audio-status.json', dict(callbacks=4, nonzero_frames=42, queue_running=True,
                muted=False, interrupted=False, last_error=0, dsp_underrun_callbacks=1))
            write(d/'frame-timing.json', dict(title_id=1, instrumented=True, uncapped=False,
                windows=[dict(frames=4, end_frame=4, guest_cpu_percent=100, guest_ticks=99,
                    guest_core_ticks=[99,0,0,0], pica_command_lists=2, pica_draw_requests=4,
                    top_buffer_swaps=2)]))
            (d/'refresh-timing.csv').write_text('refresh,elapsed_ns\n1,10000000\n2,20000000\n'
                                                '3,30000000\n4,20000000\n')
            for folder, frame in [(d/'parity-2',2),(d,4)]:
                write(folder/'benchmark-frame.json', dict(frame=frame, width=400, height=480,
                    gl_error=0, origin='bottom_left', format='RGBA8'))
                (folder/'benchmark-frame.rgba').write_bytes(bytes(400*480*4))

    def check(self):
        return compare(self.a,self.b,2)

    def test_thermal_history(self):
        from tools.compare_ios_refresh import thermal_samples
        data = self.a/'data'
        start = data/'thermal-start.txt'
        history = data/'power-temp.txt'
        start.write_text('0')
        self.assertIsNone(thermal_samples(data, 185, 1)['samples'])
        with self.assertRaisesRegex(ValueError, 'missing thermal history'):
            compare(self.a, self.b, 2, require_thermal_history=True)
        history.write_text('60 0\n120 1\n180 0\n')
        self.assertEqual(thermal_samples(data, 185, 0),
                         dict(samples=3, first_fair_refresh=120))
        for end in [2, 3, None, False]:
            with self.assertRaisesRegex(ValueError, 'thermal end'):
                thermal_samples(data, 185, end)
        start.write_text('1')
        with self.assertRaisesRegex(ValueError, 'nominal'):
            thermal_samples(data, 185, 0)
        start.write_text('0')
        for rows in ['60 0', '60 0\n60 0', '60 2\n120 0', '60 3\n120 0', '60 -1\n120 1']:
            history.write_text(rows)
            with self.assertRaisesRegex(ValueError, 'thermal'):
                thermal_samples(data, 120, 0)

    def test_windows_and_modes(self):
        report = self.check()
        self.assertEqual(report['guest_windows_compared'],1)
        self.assertEqual(report['reference']['slowest_window'],[2,3])
        self.assertEqual(report['reference']['slowest_mean_ms'],25)
        self.assertEqual(summarize([1,2,9],2)['slowest_window'],[2,3])
        status = self.b/'data/benchmark-status.json'
        write(status, dict(json.loads(status.read_text()), refresh_only=True))
        with self.assertRaisesRegex(ValueError,'timing mode'):
            self.check()
        plan = json.loads((self.b/'PLAN.json').read_text())
        del plan['CARA_REFRESH_TIMING']
        write(self.b/'PLAN.json',dict(plan,CARA_REFRESH_ONLY='1'))
        with self.assertRaisesRegex(ValueError, 'unexpected full timing'):
            self.check()
        (self.b/'data/frame-timing.json').unlink()
        self.assertEqual(self.check()['guest_windows_compared'],0)

    def test_matching_intervals(self):
        p = self.b/'PLAN.json'
        plan = dict(json.loads(p.read_text()), CARA_IOS_PIPELINE_CACHE='1',
                    CARA_IOS_PREDICTIVE_GLES='1', CARA_RENDER_BOOKKEEPING_PROFILE='1')
        write(p, plan)
        (self.b/'data/refresh-timing.csv').write_text(
            'refresh,elapsed_ns\n1,40000000\n2,17000000\n3,8000000\n4,5000000\n')
        result = self.check()
        a, b = result['reference'], result['candidate']
        self.assertEqual(b['at_reference_peak_ms'], 8)
        self.assertEqual(b['at_candidate_peak_ms'], 40)
        self.assertEqual(b['at_reference_window'], dict(first=2, last=3, mean_ms=12.5,
                                                         p99_ms=17, above_native_budget=1))
        self.assertEqual(b['at_candidate_window']['first'], 1)
        self.assertEqual(a['at_reference_window']['mean_ms'], 25)
        self.assertEqual(b['tuning']['CARA_IOS_PIPELINE_CACHE'], '1')
        self.assertEqual(b['probes']['CARA_RENDER_BOOKKEEPING_PROFILE'], '1')
        write(p, dict(plan, CARA_IOS_PIPELINE_CACHE='yes'))
        with self.assertRaisesRegex(ValueError, 'pipeline switch'):
            self.check()

    def test_category_validation(self):
        plan = self.b/'PLAN.json'
        write(plan, dict(json.loads(plan.read_text()), CARA_CPU_CATEGORY_TIMING='1'))
        with self.assertRaisesRegex(ValueError, 'category mode'):
            self.check()
        path = self.b/'data/frame-timing.json'
        data = dict(json.loads(path.read_text()), cpu_category_timing=True,
                    cpu_category_names=['others', 'cpu_execution_including_memory', 'hle_svc',
                                        'gpu_command', 'dsp_hle_tick'])
        w = data['windows'][0]
        w.update(cpu_category_ns=[0, 4000000, 0, 0, 0], cpu_category_entries=[1, 2, 0, 0, 0],
                 cpu_category_clock_failures=0, cpu_category_overflows=0, cpu_category_clock_reads=6)
        write(path, data)
        totals = self.check()['candidate']['cpu_category_ms_per_refresh']
        self.assertEqual(totals['cpu_execution_including_memory'], 1)
        for key, val in [('clock_failures', 1), ('overflows', 1), ('clock_reads', 4),
                         ('ns', [1]), ('entries', [1, -1, 0, 0, 0])]:
            write(path, dict(data, windows=[{**w, 'cpu_category_'+key:val}]))
            with self.assertRaisesRegex(ValueError, 'category sample'):
                self.check()

        write(path, data)
        write(plan, dict(json.loads(plan.read_text()), CARA_HITCH_BREAKDOWN='1'))
        csv = self.b/'data/hitch-breakdown.csv'
        header = 'refresh,elapsed_ns,refresh_step,clock_failures,counter_overflows'
        for name in data['cpu_category_names']:
            header += ',' + name + '_ns,' + name + '_entries'
        rows = [header]
        for i, ms in enumerate([10, 20, 30, 20], 1):
            counts = [int(i == 1), int(i <= 2), 0, 0, 0]
            cells = [f'{int(i <= 2 and j == 1)*2000000},{count}' for j, count in enumerate(counts)]
            rows.append(f'{i},{ms*1000000},1,0,0,' + ','.join(cells))
        text = '\n'.join(rows) + '\n'
        csv.write_text(text)
        report = self.check()['candidate']
        self.assertEqual(report['slowest_window_cpu_category_ms_per_refresh']
                         ['cpu_execution_including_memory'], 1)
        for bad in (text.replace('2000000,1,', '2000001,1,', 1), text + rows[-1],
                    text.replace('2,20000000,', '2,20000001,'), '\n'.join(rows[:-1])):
            csv.write_text(bad)
            with self.assertRaises(ValueError):
                self.check()

    def test_primer_seed(self):
        for i, root in enumerate((self.a, self.b)):
            path = root/'PLAN.json'
            write(path, dict(json.loads(path.read_text()), CARA_IOS_PIPELINE_CACHE='1',
                             CARA_IOS_PREDICTIVE_GLES='1', CARA_IOS_FIRST_DRAW_PRIME=str(i)))
            folder = root/'check'/'cache'
            folder.mkdir(parents=True)
            (folder/'test.cara-pso1').write_bytes(b'archive')
            (folder/'test.cara-pso1.firstdraw1').write_bytes(b'hints')
        self.assertEqual(self.check()['captures_compared'], 2)
        for file in folder.iterdir():
            original = file.read_bytes()
            file.write_bytes(original + b'x')
            with self.assertRaisesRegex(ValueError, 'primer inputs differ'):
                self.check()
            file.write_bytes(original)
        (folder/'test.cara-pso1.firstdraw1').unlink()
        with self.assertRaisesRegex(ValueError, 'primer seed'):
            self.check()

    def test_secondary_override(self):
        plan = self.b/'PLAN.json'
        key = 'CARA_FASTINTERP_SECONDARY_LINK'
        for value in ['0','1','2']:
            write(plan, {**json.loads(plan.read_text()), key: value})
            if value == '2':
                with self.assertRaisesRegex(ValueError, 'interpreter setting'):
                    self.check()
            else:
                self.assertEqual(self.check()['candidate']['tuning'][key], value)

    def test_identity_counters(self):
        plan = self.b/'PLAN.json'
        write(plan, dict(json.loads(plan.read_text()), CARA_VERTEX_INDEX_IDENTITY_REUSE='1'))
        with self.assertRaisesRegex(ValueError, 'index counters'):
            self.check()
        path = self.b/'data/benchmark-status.json'
        write(path, dict(json.loads(path.read_text()), index_hits=8, index_bytes_avoided=512))
        self.assertEqual(self.check()['candidate']['index_hits'], 8)

    def test_capacity_override(self):
        p = self.b/'PLAN.json'
        plan = json.loads(p.read_text())
        for value in ('16384', '32768'):
            write(p, dict(plan, CARA_FASTINTERP_CACHE_ENTRIES=value))
            result = self.check()
            self.assertEqual(result['candidate']['tuning']['CARA_FASTINTERP_CACHE_ENTRIES'], value)
            self.assertIsNone(result['reference']['tuning']['CARA_FASTINTERP_CACHE_ENTRIES'])
        write(p, dict(plan, CARA_FASTINTERP_CACHE_ENTRIES='32K'))
        with self.assertRaisesRegex(ValueError, 'capacity'):
            self.check()

    def test_reject_drift(self):
        for name, key, value in [('PLAN.json','CARA_TEST_PRESS_A_FRAMES','3'),
                                 ('data/benchmark-status.json','guest_cpu_percent',99),
                                 ('data/benchmark-status.json','host_presentation_coalesced',1),
                                 ('data/benchmark-status.json','gpu_vertices',13),
                                 ('data/audio-status.json','muted',True)]:
            p = self.b/name
            old = p.read_bytes()
            write(p,{**json.loads(old),key:value})
            with self.subTest(key=key), self.assertRaises(ValueError):
                self.check()
            p.write_bytes(old)
        p = self.b/'data/frame-timing.json'
        timing = json.loads(p.read_text())
        timing['windows'][0]['guest_ticks'] += 1
        write(p,timing)
        with self.assertRaisesRegex(ValueError,'ledger'):
            self.check()

    def test_reject_bad_csv(self):
        p = self.b/'data/refresh-timing.csv'
        old = p.read_text()
        for new in ['1,1','3,1','2,0','2,-1','2,1,1']:
            p.write_text(old.replace('2,20000000',new))
            with self.subTest(row=new), self.assertRaises(ValueError):
                self.check()

    def test_reject_panel_change(self):
        for location in ('parity-2/',''):
            p = self.b/'data'/location/'benchmark-frame.rgba'
            raw = bytearray(p.read_bytes())
            for pos in (40*4,240*400*4):
                raw[pos] ^= 1
                p.write_bytes(raw)
                with self.assertRaisesRegex(ValueError,'dual-screen'):
                    self.check()
                raw[pos] ^= 1
            p.write_bytes(raw)

    def draw_fixture(self, cpu=False):
        from tools.compare_ios_refresh import DRAW_FIELDS, DRAW_COSTS
        for root in (self.a, self.b):
            plan = root/'PLAN.json'
            opts = dict(json.loads(plan.read_text()), CARA_HITCH_BREAKDOWN='1',
                        CARA_RENDER_BOOKKEEPING_PROFILE='1')
            if cpu:
                opts.update(CARA_HOST_CPU_TIMING='1', CARA_EAGL_THREADED='1' if root == self.b else '0')
            write(plan, opts)
            header = ('refresh,elapsed_ns,refresh_step,host_submissions,host_coalesced,bookkeeping,'
                      + ','.join(DRAW_FIELDS))
            rows = [f'{i},{ns}000000,1,1,0,1' + ',0' * len(DRAW_FIELDS)
                    for i, ns in enumerate([10,20,30,20], 1)]
            rows[-1] = '4,20000000,1,1,0,1,99,0,0,0,99,2,4,2,4,0,12,0'
            csv = root/'data/hitch-breakdown.csv'
            if cpu:
                header += ',' + ','.join(k+'_ns' for k in DRAW_COSTS)
                rows = [r + ',1000000,3000000' + ',2000000' * 6 for r in rows]
            csv.write_text('\n'.join([header, *rows]))
        return csv, header, rows


    def test_pacing(self):
        self.draw_fixture(cpu=True)
        for root in (self.a, self.b):
            plan = root/'PLAN.json'
            write(plan, dict(json.loads(plan.read_text()), CARA_TEST_PACE_TRACE='1',
                             CARA_TEST_MACH_WAIT='1' if root == self.b else '0'))
            path = root/'data/pace-attribution.csv'
            header = 'refresh,present_calls,present_ns,sleep_calls,requested_ns,slept_ns,overshoot_ns'
            rows = ['1,1,10,0,0,0,0', '2,1,10,1,1000000,2500000,1500000',
                    '3,1,20,1,0,100,0', '4,1,30,1,100,110,10']
            path.write_text('\n'.join([header, *rows]))
        result = self.check()['candidate']['pacing']
        self.assertEqual(result['positive_waits'], 2)
        self.assertEqual(result['over_1_ms'], 1)
        self.assertEqual(result['p99_overshoot_ms'], 1.5)
        for bad in ['4,1,30,1,100,50,0', '4,1,30,0,0,200,0', '4,1,3000000,0,0,0,0',
                    '4,2,30,1,100,110,10', '3,1,30,1,100,110,10', '']:
            path.write_text('\n'.join([header, *rows[:-1], bad]))
            with self.assertRaisesRegex(ValueError, 'pace'):
                self.check()

    def test_pace_configuration(self):
        self.draw_fixture(cpu=True)
        plan = self.b/'PLAN.json'
        opts = json.loads(plan.read_text())
        write(plan, dict(opts, CARA_TEST_MACH_WAIT='1'))
        with self.assertRaisesRegex(ValueError, 'Mach wait requires'):
            self.check()
        write(plan, dict(opts, CARA_TEST_PACE_TRACE='1'))
        with self.assertRaisesRegex(ValueError, 'missing or unexpected'):
            self.check()
        write(plan, opts)
        (self.b/'data/pace-attribution.csv').touch()
        with self.assertRaisesRegex(ValueError, 'missing or unexpected'):
            self.check()

    def test_draw_switches(self):
        p = self.b/'PLAN.json'
        write(p, dict(json.loads(p.read_text()), CARA_GPU_RETAIN_INPUT_BINDINGS='1'))
        with self.assertRaisesRegex(ValueError, 'full per-refresh'):
            self.check()
        csv, header, rows = self.draw_fixture()
        self.assertEqual(self.check()['draw_rows_compared'], 4)
        plan = json.loads(p.read_text())
        del plan['CARA_GPU_RETAIN_INPUT_BINDINGS']
        for key in ('CARA_PICA_VS_UNIFORM_EXTRAS', 'CARA_PICA_VS_UNIFORM_VECTORS',
                    'CARA_FASTINTERP_SIMD_TAGS', 'CARA_PACKED_STAGING_REUSE',
                     'CARA_EAGL_THREADED', 'CARA_GL_IMPLICIT_FLUSH', 'CARA_GLES_DEFER_UNUSED_LUTS'):
            write(p, {**plan, key: 'yes'})
            with self.assertRaisesRegex(ValueError, 'pipeline switch'):
                self.check()
            write(p, {**plan, key: '1'})
            self.assertEqual(self.check()['draw_rows_compared'], 4)
        for bad, error in [([*rows[:-1], rows[-1].replace('99','98')], 'draw totals'),
                           (rows + rows[:1], 'extra draw'), (rows[:-1], 'invalid draw'),
                           ([rows[0][:-1] + '1', *rows[1:]], 'draw ledger mismatch'),
                           ([rows[0].replace('10000000','10000001'), *rows[1:]], 'invalid draw')]:
            csv.write_text('\n'.join([header, *bad]))
            with self.assertRaisesRegex(ValueError, error):
                self.check()

    def test_interval(self):
        with self.assertRaisesRegex(ValueError, 'needs host CPU'):
            compare(self.a, self.b, 2, interval=(2, 3))
        csv, header, rows = self.draw_fixture(cpu=True)
        rows[3] = rows[3].replace(',1000000,3000000,', ',4000000,5000000,')
        csv.write_text('\n'.join([header, *rows]))
        result = compare(self.a, self.b, 2, interval=(2, 3))['candidate']
        self.assertEqual(result['cpu_timing']['owner_cpu']['p99_ms'], 4)
        self.assertEqual(result['cpu_timing']['process_cpu']['peak_refresh'], 4)
        self.assertEqual(result['interval']['owner_cpu']['p99_ms'], 1)
        self.assertEqual(result['interval']['elapsed'],
                         dict(mean_ms=25, p99_ms=30, max_ms=30, peak_refresh=3))
        for pair in [(0, 1), (2, 1), (1, 5), (1, True)]:
            with self.assertRaisesRegex(ValueError, 'invalid refresh interval'):
                compare(self.a, self.b, 2, interval=pair)
        rows[3] = rows[3].replace('99', '98')
        csv.write_text('\n'.join([header, *rows]))
        with self.assertRaisesRegex(ValueError, 'draw totals'):
            compare(self.a, self.b, 2, interval=(2, 3))

    def test_draw_costs(self):
        csv, _, _ = self.draw_fixture(cpu=True)
        result = self.check()['candidate']
        self.assertEqual(result['cpu_ms_per_refresh'], {'owner_cpu': 1, 'process_cpu': 3})
        self.assertEqual(result['elapsed_ms_per_refresh']['stream_map'], 2)
        csv.write_text(csv.read_text().replace(',3000000,', ',-1,'))
        with self.assertRaisesRegex(ValueError, 'negative process_cpu'):
            self.check()

    def test_pooled_uploads(self):
        from tools.compare_ios_refresh import UPLOAD_FIELDS
        _, header, rows = self.draw_fixture()
        header += ',vertex_gl_image_calls,vertex_storage_allocations,vertex_upload_fallbacks,' + ','.join(UPLOAD_FIELDS)
        rows[-1] = rows[-1][:-1] + '4'
        for root, suffix in [(self.a, ',0,128,0,2,0'), (self.b, ',0,32,96,1,1')]:
            path = root/'data/hitch-breakdown.csv'
            path.write_text('\n'.join([header] + [r + ',0,0' + suffix for r in rows]))
        report = compare(self.a, self.b, 2, verify_uploads=True)
        self.assertEqual(report['draw_rows_compared'], 4)
        self.assertEqual(report['candidate']['uploads']['vertex_upload_reused_bytes'], 384)
        original = path.read_text()
        for bad, error in [(',0,32,95,1,1', 'draw ledger mismatch'),
                           (',0,32,96,1,0', 'draw ledger mismatch'),
                           (',1,32,96,1,1', 'unsupported upload'),
                           (',0,-1,129,1,1', 'negative upload')]:
            path.write_text(original.replace(',0,32,96,1,1', bad, 1))
            with self.assertRaisesRegex(ValueError, error):
                compare(self.a, self.b, 2, verify_uploads=True)

    def test_phase_samples(self):
        from tools.compare_ios_refresh import SAMPLED_PHASES
        plan = self.b/'PLAN.json'
        write(plan, dict(json.loads(plan.read_text()), CARA_PHASE_CPU_TIMING='1'))
        path = self.b/'data/frame-timing.json'
        data = json.loads(path.read_text())
        window = data['windows'][0]
        for phase in SAMPLED_PHASES:
            for suffix in ('samples', 'sample_clock_failures', 'sample_cpu_ms', 'sample_wall_ms'):
                window[phase + '_' + suffix] = 0
        write(path, data)
        with self.assertRaisesRegex(ValueError, 'missing phase'):
            self.check()
        window.update(draw_submit_samples=3, draw_submit_sample_cpu_ms=1.5,
                      draw_submit_sample_wall_ms=2.0)
        write(path, data)
        self.assertEqual(self.check()['candidate']['phase_samples'],
                         {'draw_submit': dict(samples=3, sampled_cpu_ms=1.5, sampled_wall_ms=2.0)})
        for key, value in [('samples', 0), ('samples', -1), ('sample_clock_failures', 1),
                           ('sample_cpu_ms', float('nan')), ('sample_wall_ms', -1)]:
            write(path, dict(data, windows=[{**window, 'draw_submit_' + key: value}]))
            with self.assertRaisesRegex(ValueError, 'invalid draw_submit'):
                self.check()
