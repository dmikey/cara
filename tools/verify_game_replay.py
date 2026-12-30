#!/usr/bin/env python3
"""Fail-closed checks for a physical gameplay replay collected into a fresh directory.

This tool never opens a game file. Human screen observations are bound to the
exact stacked LCD capture by SHA-256; they are not inferred from pixel statistics.
"""

import argparse
import hashlib
import json
import math
from pathlib import Path
import re
import sys


FAULT = re.compile(
    r"GPU Address Fault|IOGPUCommandQueueErrorDomain Code=11|"
    r"MTLCommandBufferErrorDomain Code=3|VK_ERROR_DEVICE_LOST|"
    r"EGL_CONTEXT_LOST|GL_OUT_OF_MEMORY|GL_INVALID_FRAMEBUFFER_OPERATION|"
    r"GPU page fault|device removed|device hung",
    re.IGNORECASE,
)
RENDER_WARNING = re.compile(
    r"Surface found with invalid pixel format|Missing pixel_format reinterpreter|"
    r"shader (?:compile|link) (?:failed|error)|framebuffer incomplete",
    re.IGNORECASE,
)


class ReplayFailure(ValueError):
    def __init__(self, category, detail):
        super().__init__(detail)
        self.category = category


def require(condition, category, detail):
    if not condition:
        raise ReplayFailure(category, detail)


def read_json(path):
    try:
        return json.loads(path.read_bytes())
    except (OSError, UnicodeError, json.JSONDecodeError) as error:
        raise ReplayFailure('ARTIFACT', f'{path.name}: {error}') from error


def read_object(path):
    value = read_json(path)
    require(isinstance(value, dict), 'ARTIFACT', f'{path.name}: expected a JSON object')
    return value


def read_bytes(path):
    try:
        return path.read_bytes()
    except OSError as error:
        raise ReplayFailure('ARTIFACT', f'{path.name}: {error}') from error


def sha(data):
    return hashlib.sha256(data).hexdigest()


def positive_number(value):
    return type(value) in (int, float) and math.isfinite(value) and value > 0


def panel_metrics(data):
    # Ignore alpha for visible detail. The screenshot format is bottom-left
    # RGBA8, with a 400x240 bottom LCD followed by a 400x240 top LCD.
    rgb = data[:len(data)//4*4]
    red = rgb[0::4]
    green = rgb[1::4]
    blue = rgb[2::4]
    alpha = rgb[3::4]
    detail = any(channel.count(channel[:1]) != len(channel)
                 for channel in (red, green, blue))
    near_black = sum(1 for r, g, b in zip(red, green, blue)
                     if max(r, g, b) <= 8) / len(red)
    return {'sha256': sha(data), 'varied_rgb': detail,
            'near_black_fraction': round(near_black, 4),
            'nonzero_alpha_fraction': round(sum(a != 0 for a in alpha) / len(alpha), 4)}


def review_template(folder, expectation):
    capture = read_object(folder/'benchmark-frame.json')
    pixels = read_bytes(folder/'benchmark-frame.rgba')
    require(len(pixels) == 400*480*4, 'PANEL', 'truncated stacked LCD capture')
    bottom = panel_metrics(pixels[:400*240*4])
    top = panel_metrics(pixels[400*240*4:])
    return {'scene': expectation.get('scene'), 'frame': capture.get('frame'),
            'capture_sha256': sha(pixels), 'reviewer': '', 'gameplay': 'untested',
            'gameplay_note': '', 'renderer_warnings_reviewed': False,
            'renderer_warning_note': '',
            'top': {'sha256': top['sha256'], 'state': 'unreviewed', 'reason': ''},
            'bottom': {'sha256': bottom['sha256'], 'state': 'unreviewed', 'reason': ''}}


def verify(folder, expectation, review):
    plan_bytes = read_bytes(folder/'plan.json')
    try:
        plan = json.loads(plan_bytes)
    except (UnicodeError, json.JSONDecodeError) as error:
        raise ReplayFailure('ARTIFACT', f'plan.json: {error}') from error
    status = read_object(folder/'benchmark-status.json')
    timing = read_object(folder/'frame-timing.json')
    capture = read_object(folder/'benchmark-frame.json')
    pixels = read_bytes(folder/'benchmark-frame.rgba')
    log = read_bytes(folder/'emulator.log').decode('utf-8', errors='replace')
    # CoreDevice console output catches Metal driver faults that never reach
    # Cara's own logger. A release replay must retain launch output as well.
    console = read_bytes(folder/'console.log').decode('utf-8', errors='replace')
    require(console.strip(), 'ARTIFACT', 'empty device console cannot establish fault-free execution')
    require(FAULT.search(log + '\n' + console) is None, 'GPU_FAULT',
            'GPU or graphics-device fault in the replay logs')

    title = expectation.get('title_id')
    require(isinstance(title, str) and re.fullmatch(r'[0-9A-Fa-f]{16}', title),
            'PLAN', 'expected title_id must be 16 hexadecimal digits')
    title_id = int(title, 16)
    fingerprint = expectation.get('engine_build_fingerprint')
    require(isinstance(fingerprint, str) and re.fullmatch(r'[a-f0-9]{64}', fingerprint),
            'PLAN', 'expected build fingerprint must be SHA-256')
    frames = expectation.get('frames')
    require(type(frames) is int and frames > 0, 'PLAN', 'expected frames must be positive')
    require(isinstance(expectation.get('scene'), str) and expectation['scene'].strip(),
            'PLAN', 'the gameplay scene must be named')
    require(expectation.get('cache') in ('cold', 'warm'), 'PLAN',
            'cold or warm shader cache state must be explicit')
    require(isinstance(expectation.get('hardware'), str) and expectation['hardware'].strip(),
            'PLAN', 'the physical device family must be named')
    require(expectation.get('cpu_backend') in ('fastinterp', 'jit') and
            expectation.get('gpu_backend') in ('native_gles3', 'native_opengl', 'native_metal'),
            'PLAN', 'the expected CPU and GPU backends must be explicit')
    require(type(expectation.get('guest_cpu_percent')) is int and
            1 <= expectation['guest_cpu_percent'] <= 100,
            'PLAN', 'expected guest CPU clock must be 1–100%')
    require(expectation.get('plan_sha256') == sha(plan_bytes), 'PLAN',
            'launch plan differs from the reviewed plan')
    require(isinstance(plan, dict) and
            plan.get('CARA_CPU_BACKEND') == expectation['cpu_backend'] and
            plan.get('CARA_PROFILE_GUEST_CPU_PERCENT') == str(expectation['guest_cpu_percent']) and
            plan.get('CARA_BENCHMARK_FRAMES') == str(frames) and
            plan.get('CARA_ADAPTIVE_GUEST_CPU') == '0' and
            plan.get('CARA_PROFILE_NO_ADAPTIVE_PRESENTATION') == '1' and
            plan.get('CARA_BENCHMARK_CAPTURE') == '1',
            'PLAN', 'fixed-clock, frame-skip-off gameplay launch contract is incomplete')
    ids = {item.upper() for item in re.findall(r'Program ID: ([0-9a-fA-F]{16})\b', log)}
    require(ids == {title.upper()}, 'BUILD_DRIFT',
            'emulator log belongs to another game or omits the title identity')
    for name, obj in (('benchmark-status', status), ('frame-timing', timing)):
        require(obj.get('title_id') == title_id, 'BUILD_DRIFT',
                f'{name} belongs to another game')
        require(obj.get('cpu_backend') == expectation.get('cpu_backend'),
                'BUILD_DRIFT', f'{name} used the wrong CPU backend')
    require(timing.get('engine_build_fingerprint') == fingerprint, 'BUILD_DRIFT',
            'timing report belongs to another engine build')
    require(status.get('gpu_backend') == expectation.get('gpu_backend'), 'BUILD_DRIFT',
            'wrong graphics backend')
    require(status.get('guest_cpu_percent') == expectation.get('guest_cpu_percent'),
            'SETTINGS', 'wrong guest CPU clock')
    require(status.get('adaptive_guest_cpu') is False and
            status.get('paused_seconds') == 0, 'SETTINGS',
            'adaptive CPU or a pause changed the workload')
    require(status.get('result_code') == 0, 'RUNTIME', 'emulator reported an error')
    require(status.get('frames') == status.get('target_frames') == frames,
            'INCOMPLETE', 'replay did not finish its requested refresh count')
    require(status.get('host_presentation_submissions') == frames and
            status.get('host_presentation_coalesced') == 0,
            'INCOMPLETE', 'host presentation skipped or coalesced refreshes')

    windows = timing.get('windows')
    require(isinstance(windows, list) and windows, 'ARTIFACT', 'no timing windows')
    end = 0
    for window in windows:
        require(isinstance(window, dict), 'ARTIFACT', 'timing window is not an object')
        count = window.get('frames')
        require(type(count) is int and count > 0 and
                window.get('end_frame') == end + count, 'ARTIFACT',
                'timing windows have a gap or overlap')
        end += count
        for key in ('mean_ms', 'p50_ms', 'p99_ms', 'max_ms'):
            require(positive_number(window.get(key)), 'ARTIFACT',
                    f'invalid timing value: {key}')
        require(window['p50_ms'] <= window['p99_ms'] <= window['max_ms'],
                'ARTIFACT', 'timing percentiles are out of order')
    require(end == frames, 'INCOMPLETE', 'timing windows end before the replay')

    require((capture.get('width'), capture.get('height'), capture.get('format'),
             capture.get('origin'), capture.get('gl_error')) ==
            (400, 480, 'RGBA8', 'bottom_left', 0), 'PANEL',
            'wrong or GL-failed LCD capture')
    captured_frame = capture.get('frame')
    require(type(captured_frame) is int and 1 <= captured_frame <= frames,
            'PANEL', 'capture frame is outside the replay')
    require(len(pixels) == 400*480*4, 'PANEL', 'truncated stacked LCD capture')
    require(review.get('capture_sha256') == sha(pixels), 'REVIEW',
            'screen review is not bound to this exact capture')
    require(review.get('frame') == captured_frame and review.get('scene') == expectation.get('scene'),
            'REVIEW', 'screen review belongs to another frame or scene')
    require(isinstance(review.get('reviewer'), str) and review['reviewer'].strip(),
            'REVIEW', 'a human reviewer must be named')
    require(review.get('gameplay') == 'pass' and
            isinstance(review.get('gameplay_note'), str) and
            len(review['gameplay_note'].strip()) >= 12,
            'REVIEW', 'the reviewer must confirm actual gameplay, not just boot')
    bottom = panel_metrics(pixels[:400*240*4])
    top = panel_metrics(pixels[400*240*4:])
    panels = {'top': top, 'bottom': bottom}
    for name, metrics in panels.items():
        finding = review.get(name)
        require(isinstance(finding, dict) and finding.get('sha256') == metrics['sha256'],
                'REVIEW', f'{name} LCD review has the wrong pixels')
        state = finding.get('state')
        require(state in ('visible', 'intentional_blank'), 'REVIEW',
                f'{name} LCD needs an explicit visual review')
        require(metrics['nonzero_alpha_fraction'] > 0.999, 'PANEL',
                f'{name} LCD has missing alpha')
        suspect = not metrics['varied_rgb'] or metrics['near_black_fraction'] >= 0.995
        if suspect:
            require(state == 'intentional_blank' and
                    isinstance(finding.get('reason'), str) and len(finding['reason'].strip()) >= 12,
                    'PANEL', f'{name} LCD appears blank; review the scene explicitly')
        else:
            require(state == 'visible', 'REVIEW',
                    f'{name} LCD has content but was marked blank')

    warnings = sorted(set(RENDER_WARNING.findall(log)))
    if warnings:
        require(review.get('renderer_warnings_reviewed') is True and
                isinstance(review.get('renderer_warning_note'), str) and
                len(review['renderer_warning_note'].strip()) >= 12,
                'RENDER_WARNING', 'review renderer warnings before accepting the replay')
    return {'verdict': 'PASS', 'title_id': title.upper(), 'scene': expectation['scene'],
            'hardware': expectation.get('hardware'), 'cache': expectation['cache'],
            'cpu_backend': expectation['cpu_backend'],
            'gpu_backend': expectation['gpu_backend'],
            'guest_cpu_percent': expectation['guest_cpu_percent'], 'frames': frames,
            'capture_frame': captured_frame, 'engine_build_fingerprint': fingerprint,
            'plan_sha256': sha(plan_bytes), 'capture_sha256': sha(pixels), 'panels': panels,
            'slowest_window_p50_ms': max(w['p50_ms'] for w in windows),
            'slowest_window_p99_ms': max(w['p99_ms'] for w in windows),
            'worst_ms': max(w['max_ms'] for w in windows),
            'renderer_warnings': warnings}


def compare_baseline(current, baseline, maximum_regression_percent,
                     require_pixel_parity=False):
    require(isinstance(baseline, dict), 'BASELINE', 'previous replay is not a JSON object')
    require(type(maximum_regression_percent) in (int, float) and
            math.isfinite(maximum_regression_percent) and
            0 <= maximum_regression_percent <= 100,
            'PLAN', 'maximum regression must be 0–100%')
    require(baseline.get('verdict') == 'PASS', 'BASELINE',
            'previous replay was not verified')
    keys = ('title_id', 'scene', 'hardware', 'cache', 'cpu_backend',
            'gpu_backend', 'guest_cpu_percent', 'frames', 'plan_sha256')
    require(all(baseline.get(key) == current.get(key) for key in keys),
            'BASELINE', 'prior replay has a different scene, device, or workload plan')
    require(isinstance(baseline.get('engine_build_fingerprint'), str) and
            re.fullmatch(r'[a-f0-9]{64}', baseline['engine_build_fingerprint']),
            'BASELINE', 'prior replay has no valid engine build fingerprint')
    if require_pixel_parity:
        require(isinstance(baseline.get('panels'), dict), 'BASELINE',
                'previous replay has no reviewed LCD panels')
        for panel in ('top', 'bottom'):
            require(isinstance(baseline['panels'].get(panel), dict), 'BASELINE',
                    f'previous replay has no reviewed {panel} LCD')
            require(current['panels'][panel]['sha256'] ==
                    baseline['panels'][panel].get('sha256'),
                    'PANEL', f'{panel} LCD differs from the verified reference pixels')
    limit = 1 + maximum_regression_percent / 100
    for key in ('slowest_window_p99_ms', 'worst_ms'):
        require(positive_number(baseline.get(key)), 'BASELINE',
                f'previous replay has no valid {key}')
        require(current[key] <= baseline[key] * limit, 'PERF',
                f'{key} increased by more than {maximum_regression_percent:g}%')
    current['baseline_engine_build_fingerprint'] = baseline['engine_build_fingerprint']
    return current


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folder', type=Path, help='one fresh physical replay artifact directory')
    parser.add_argument('--expect', type=Path, required=True)
    parser.add_argument('--review', type=Path)
    parser.add_argument('--prepare-review', type=Path,
                        help='write an unapproved screenshot-bound review template')
    parser.add_argument('--baseline', type=Path,
                        help='previous verified replay for the same workload')
    parser.add_argument('--max-regression-percent', type=float, default=10.0)
    parser.add_argument('--require-pixel-parity', action='store_true',
                        help='require exact top and bottom LCD pixels against --baseline')
    parser.add_argument('--output', type=Path)
    args = parser.parse_args()
    if args.prepare_review:
        try:
            require(not args.prepare_review.exists(), 'REVIEW', 'review file already exists')
            template = review_template(args.folder, read_object(args.expect))
            args.prepare_review.write_text(json.dumps(template, sort_keys=True, indent=2) + '\n')
        except ReplayFailure as error:
            print(json.dumps({'verdict': 'FAIL', 'category': error.category,
                              'detail': str(error)}, sort_keys=True, indent=2))
            return 1
        except OSError as error:
            print(json.dumps({'verdict': 'FAIL', 'category': 'ARTIFACT',
                              'detail': str(error)}, sort_keys=True, indent=2))
            return 1
        print(args.prepare_review)
        return 0
    if not args.review:
        parser.error('--review is required unless --prepare-review is used')
    if args.require_pixel_parity and not args.baseline:
        parser.error('--require-pixel-parity needs --baseline')
    try:
        result = verify(args.folder, read_object(args.expect), read_object(args.review))
        if args.baseline:
            result = compare_baseline(result, read_json(args.baseline),
                                      args.max_regression_percent,
                                      args.require_pixel_parity)
    except ReplayFailure as error:
        result = {'verdict': 'FAIL', 'category': error.category, 'detail': str(error)}
    encoded = json.dumps(result, sort_keys=True, indent=2) + '\n'
    if args.output:
        args.output.write_text(encoded)
    print(encoded, end='')
    return 0 if result['verdict'] == 'PASS' else 1


if __name__ == '__main__':
    sys.exit(main())
