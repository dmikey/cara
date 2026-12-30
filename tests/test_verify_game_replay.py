import hashlib
import json
from pathlib import Path
import tempfile
import unittest

from tools.verify_game_replay import ReplayFailure, compare_baseline, review_template, verify
from tools.verify_compatibility_suite import verify_suite


class ReplayGateTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.folder = Path(self.tmp.name)
        # Distinct, visible LCDs. The gate never assumes the two panels match.
        self.bottom = bytes((20, 50, 80, 255, 90, 80, 30, 255)) * (400*240//2)
        self.top = bytes((2, 170, 55, 255, 80, 30, 120, 255)) * (400*240//2)
        self.pixels = self.bottom + self.top
        self.expect = dict(title_id='000400000018F100', scene='battle-first-turn',
                           cache='warm',
                           hardware='ipad-m4', frames=120,
                           engine_build_fingerprint='a'*64,
                           gpu_backend='native_gles3', cpu_backend='fastinterp',
                           guest_cpu_percent=100)
        self.write('plan.json', dict(CARA_CPU_BACKEND='fastinterp',
                   CARA_PROFILE_GUEST_CPU_PERCENT='100', CARA_BENCHMARK_FRAMES='120',
                   CARA_ADAPTIVE_GUEST_CPU='0', CARA_PROFILE_NO_ADAPTIVE_PRESENTATION='1',
                   CARA_BENCHMARK_CAPTURE='1'))
        self.expect['plan_sha256'] = hashlib.sha256(
            (self.folder/'plan.json').read_bytes()).hexdigest()
        self.review = dict(capture_sha256=hashlib.sha256(self.pixels).hexdigest(),
                           frame=120, scene='battle-first-turn', reviewer='QA operator',
                           gameplay='pass', gameplay_note='Played the first battle turn.',
                           top=dict(sha256=hashlib.sha256(self.top).hexdigest(), state='visible'),
                           bottom=dict(sha256=hashlib.sha256(self.bottom).hexdigest(), state='visible'))
        self.write('benchmark-status.json', dict(title_id=int(self.expect['title_id'], 16),
                   frames=120, target_frames=120, result_code=0, cpu_backend='fastinterp',
                   gpu_backend='native_gles3', guest_cpu_percent=100,
                   adaptive_guest_cpu=False, paused_seconds=0,
                   host_presentation_submissions=120, host_presentation_coalesced=0))
        self.write('frame-timing.json', dict(title_id=int(self.expect['title_id'], 16),
                   cpu_backend='fastinterp', engine_build_fingerprint='a'*64,
                   windows=[dict(end_frame=60, frames=60, mean_ms=14, p50_ms=13,
                                 p99_ms=20, max_ms=24),
                            dict(end_frame=120, frames=60, mean_ms=15, p50_ms=14,
                                 p99_ms=23, max_ms=31)]))
        self.write('benchmark-frame.json', dict(width=400, height=480, format='RGBA8',
                   origin='bottom_left', gl_error=0, frame=120))
        (self.folder/'benchmark-frame.rgba').write_bytes(self.pixels)
        (self.folder/'emulator.log').write_text('Program ID: 000400000018F100\n')
        (self.folder/'console.log').write_text('Launched Cara\n')

    def write(self, name, obj):
        (self.folder/name).write_text(json.dumps(obj))

    def mutate(self, name, **changes):
        obj = json.loads((self.folder/name).read_text())
        obj.update(changes)
        self.write(name, obj)

    def fails(self, category):
        with self.assertRaises(ReplayFailure) as error:
            verify(self.folder, self.expect, self.review)
        self.assertEqual(error.exception.category, category)

    def test_completed_physical_replay(self):
        result = verify(self.folder, self.expect, self.review)
        self.assertEqual(result['verdict'], 'PASS')
        self.assertEqual(result['slowest_window_p99_ms'], 23)
        self.assertEqual(result['worst_ms'], 31)
        self.assertNotEqual(result['panels']['top']['sha256'],
                            result['panels']['bottom']['sha256'])

    def test_review_template_cannot_pass_without_human(self):
        template = review_template(self.folder, self.expect)
        self.assertEqual(template['capture_sha256'], self.review['capture_sha256'])
        with self.assertRaises(ReplayFailure):
            verify(self.folder, self.expect, template)

    def test_matched_p99_regression_is_blocked(self):
        baseline = verify(self.folder, self.expect, self.review)
        self.mutate('frame-timing.json', windows=[
            dict(end_frame=60, frames=60, mean_ms=14, p50_ms=13, p99_ms=20, max_ms=24),
            dict(end_frame=120, frames=60, mean_ms=15, p50_ms=14, p99_ms=28, max_ms=32)])
        current = verify(self.folder, self.expect, self.review)
        with self.assertRaises(ReplayFailure) as error:
            compare_baseline(current, baseline, 10)
        self.assertEqual(error.exception.category, 'PERF')

    def test_unmatched_baseline_is_not_a_performance_comparison(self):
        current = verify(self.folder, self.expect, self.review)
        baseline = dict(current, hardware='different-device')
        with self.assertRaises(ReplayFailure) as error:
            compare_baseline(current, baseline, 10)
        self.assertEqual(error.exception.category, 'BASELINE')

    def test_malformed_baseline_fails_cleanly(self):
        current = verify(self.folder, self.expect, self.review)
        baseline = dict(current)
        del baseline['engine_build_fingerprint']
        with self.assertRaises(ReplayFailure) as error:
            compare_baseline(current, baseline, 10)
        self.assertEqual(error.exception.category, 'BASELINE')

    def test_optional_exact_pixel_parity_catches_color_change(self):
        baseline = verify(self.folder, self.expect, self.review)
        current = json.loads(json.dumps(baseline))
        current['panels']['top']['sha256'] = 'f'*64
        with self.assertRaises(ReplayFailure) as error:
            compare_baseline(current, baseline, 10, require_pixel_parity=True)
        self.assertEqual(error.exception.category, 'PANEL')
        self.assertEqual(compare_baseline(current, baseline, 10)['verdict'], 'PASS')

    def test_metal_address_fault_overrides_successful_status(self):
        (self.folder/'console.log').write_text(
            'GLDRendererMetal: Caused GPU Address Fault Error\n')
        self.fails('GPU_FAULT')

    def test_stale_successful_report_is_incomplete(self):
        self.mutate('benchmark-status.json', frames=119)
        self.fails('INCOMPLETE')

    def test_wrong_build_rejected(self):
        self.mutate('frame-timing.json', engine_build_fingerprint='b'*64)
        self.fails('BUILD_DRIFT')

    def test_adaptive_presentation_plan_rejected(self):
        self.mutate('plan.json', CARA_PROFILE_NO_ADAPTIVE_PRESENTATION='0')
        self.expect['plan_sha256'] = hashlib.sha256(
            (self.folder/'plan.json').read_bytes()).hexdigest()
        self.fails('PLAN')

    def test_boot_is_not_accepted_as_gameplay(self):
        self.review['gameplay'] = 'untested'
        self.fails('REVIEW')

    def test_review_bound_to_exact_capture(self):
        self.review['capture_sha256'] = '0'*64
        self.fails('REVIEW')

    def test_flat_panel_requires_explicit_scene_review(self):
        self.bottom = bytes((0, 0, 0, 255)) * (400*240)
        self.pixels = self.bottom + self.top
        (self.folder/'benchmark-frame.rgba').write_bytes(self.pixels)
        self.review['capture_sha256'] = hashlib.sha256(self.pixels).hexdigest()
        self.review['bottom']['sha256'] = hashlib.sha256(self.bottom).hexdigest()
        self.fails('PANEL')
        self.review['bottom'].update(state='intentional_blank',
                                     reason='The lower LCD is intentionally dark here.')
        self.assertEqual(verify(self.folder, self.expect, self.review)['verdict'], 'PASS')

    def test_renderer_warning_requires_review(self):
        (self.folder/'emulator.log').write_text(
            'Program ID: 000400000018F100\nSurface found with invalid pixel format\n')
        self.fails('RENDER_WARNING')
        self.review.update(renderer_warnings_reviewed=True,
                           renderer_warning_note='Confirmed both LCDs against a physical replay.')
        self.assertEqual(verify(self.folder, self.expect, self.review)['verdict'], 'PASS')

    def test_missing_console_never_passes(self):
        (self.folder/'console.log').unlink()
        self.fails('ARTIFACT')

    def test_empty_console_never_passes(self):
        (self.folder/'console.log').write_text('')
        self.fails('ARTIFACT')

    def test_malformed_timing_window_fails_cleanly(self):
        self.mutate('frame-timing.json', windows=[None])
        self.fails('ARTIFACT')

    def test_malformed_status_fails_cleanly(self):
        self.write('benchmark-status.json', [])
        self.fails('ARTIFACT')

    def suite(self, required=None):
        self.write('expect.json', self.expect)
        self.write('review.json', self.review)
        return verify_suite(dict(required_scenes=required or [self.expect['scene']],
                                 runs=[dict(scene=self.expect['scene'],
                                            folder=str(self.folder),
                                            expect=str(self.folder/'expect.json'),
                                            review=str(self.folder/'review.json'))]))

    def test_release_suite_requires_all_named_gameplay_scenes(self):
        result = self.suite(['battle-first-turn', 'second-title-gameplay'])
        self.assertEqual(result['verdict'], 'FAIL')
        self.assertEqual(result['scenes'][0]['verdict'], 'PASS')
        self.assertEqual(result['scenes'][1]['category'], 'MISSING')

    def test_release_suite_rejects_a_gpu_fault(self):
        (self.folder/'console.log').write_text('GPU Address Fault\n')
        result = self.suite()
        self.assertEqual(result['verdict'], 'FAIL')
        self.assertEqual(result['scenes'][0]['category'], 'GPU_FAULT')


if __name__ == '__main__':
    unittest.main()
