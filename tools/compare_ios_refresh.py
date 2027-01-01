#!/usr/bin/env python3
"""Compare paced iOS GLES run folders containing PLAN.json and data/.

Diagnostic only. Refresh-only mode has no guest ledger. Report that limitation
even when both screens and aggregate draw counts match.
"""
import argparse
import csv
import json
import math
from itertools import zip_longest
from pathlib import Path

RATE = 59.833997376556916
BUDGET = 1000 / RATE
DIAGNOSTICS = {"CARA_REFRESH_ONLY", "CARA_REFRESH_TIMING", "CARA_FRAME_TIMING",
               "CARA_HOST_CPU_TIMING", "CARA_TIMING_WINDOW_FRAMES", "CARA_MORTON_RUN",
               "CARA_REFRESH_RUN"}
PHASE_CPU = "CARA_PHASE_CPU_TIMING"
PACE = "CARA_TEST_PACE_TRACE"
PROBES = {PACE, PHASE_CPU, "CARA_CPU_CATEGORY_TIMING", "CARA_HITCH_BREAKDOWN", "CARA_RENDER_BOOKKEEPING_PROFILE"}
IDENTITY = "CARA_VERTEX_INDEX_IDENTITY_REUSE"
PRIMER = "CARA_IOS_FIRST_DRAW_PRIME"
DRAW_SWITCHES = {"CARA_TEST_MACH_WAIT", "CARA_TEST_LDR_ALU72",
                 "CARA_PICA_VS_UNIFORM_EXTRAS", "CARA_PICA_VS_UNIFORM_VECTORS",
                 "CARA_FASTINTERP_SIMD_TAGS", "CARA_PACKED_STAGING_REUSE",
                 "CARA_GPU_RETAIN_INPUT_BINDINGS", "CARA_GLES_DEFER_UNUSED_LUTS",
                 "CARA_EAGL_THREADED", "CARA_GL_IMPLICIT_FLUSH"}
SWITCHES = DRAW_SWITCHES | {PRIMER, IDENTITY, "CARA_FASTINTERP_SECONDARY_LINK",
                            "CARA_IOS_PIPELINE_CACHE", "CARA_IOS_PREDICTIVE_GLES"}
TUNING = SWITCHES | {"CARA_FASTINTERP_CACHE_ENTRIES", "CARA_VERTEX_UPLOAD_ORDER_REUSE",
                     "CARA_VERTEX_UPLOAD_REUSE", "CARA_VERTEX_INDEX_CACHE"}


def require(ok, message):
    if not ok:
        raise ValueError(message)


def read(path):
    return json.loads(path.read_bytes())


def summarize(times, width):
    require(0 < width <= len(times), "invalid sustained window")
    elapsed = sum(times[:width])
    peak, start = elapsed, 1
    for i in range(width, len(times)):
        elapsed += times[i] - times[i-width]
        if elapsed > peak:
            peak, start = elapsed, i - width + 2
    return dict(refreshes=len(times), mean_ms=sum(times)/len(times),
                p99_ms=sorted(times)[math.ceil(len(times)*.99)-1],
                max_ms=max(times), peak_refresh=times.index(max(times))+1,
                over_25_ms=sum(t > 25 for t in times),
                slowest_window=[start, start+width-1],
                slowest_mean_ms=peak/width,
                slowest_excess_ms_per_refresh=max(0, peak/width-BUDGET))


def pace_stats(data, times):
    # The interval stamp precedes the wait. Each CSV row already includes
    # the preceding wait and the current renderbuffer submission.
    waits, presents = [], []
    with (data/'pace-attribution.csv').open(newline='') as p, (data/'hitch-breakdown.csv').open(newline='') as h:
        reader = csv.reader(p)
        require(next(reader, None) == ['refresh', 'present_calls', 'present_ns', 'sleep_calls',
                                       'requested_ns', 'slept_ns', 'overshoot_ns'], 'invalid pace header')
        hitches = csv.DictReader(h)
        fields = hitches.fieldnames or []
        require(len(set(fields)) == len(fields) and
                {'refresh', 'host_submissions', 'host_coalesced', 'elapsed_ns', 'present_ns'} <= set(fields),
                'invalid pace hitch header')
        for i, ms in enumerate(times, 1):
            row, hitch = next(reader, None), next(hitches, None)
            require(row and len(row) == 7 and hitch and None not in hitch and None not in hitch.values(), f'missing pace data at {i}')
            frame, calls, present, sleeps, requested, slept, late = map(int, row)
            require(frame == i == int(hitch['refresh']) and int(hitch['elapsed_ns'])/1e6 == ms
                    and calls == 1 == int(hitch['host_submissions']) and not int(hitch['host_coalesced']),
                    f'pace alignment at {i}')
            require(0 <= present <= int(hitch['present_ns']) and present + slept <= int(hitch['elapsed_ns'])
                    and sleeps in (0, 1) and min(requested, slept, late) >= 0
                    and (sleeps or not slept) and (requested or not late)
                    and (not requested or (sleeps and abs(requested + late - slept) <= 1)),
                    f'invalid pace duration at {i}')
            if requested:
                waits.append(late/1e6)
            presents.append(present/1e6)
        require(next(reader, None) is None and next(hitches, None) is None, 'extra pace data')
    return dict(positive_waits=len(waits), over_1_ms=sum(x > 1 for x in waits),
                mean_overshoot_ms=sum(waits)/len(waits) if waits else None,
                p99_overshoot_ms=sorted(waits)[math.ceil(.99*len(waits))-1] if waits else None,
                mean_present_call_ms=sum(presents)/len(presents))


def check_categories(data, timing, times, report):
    """Check private per-refresh CPU deltas against the original window totals."""
    names = timing['cpu_category_names']
    with (data/'hitch-breakdown.csv').open(newline='') as f:
        reader = csv.DictReader(f)
        fields = reader.fieldnames or []
        require(len(set(fields)) == len(fields), "duplicate category column")
        rows = []
        for w in timing['windows']:
            ns, entries = [0]*len(names), [0]*len(names)
            for _ in range(w['frames']):
                r = next(reader, None)
                i = len(rows)
                require(r is not None and None not in r and int(r['refresh']) == i+1
                        and int(r['refresh_step']) == 1
                        and int(r['elapsed_ns']) == round(times[i]*1e6)
                        and int(r['clock_failures']) == int(r['counter_overflows']) == 0,
                        "invalid CPU category interval")
                values = {}
                for j, name in enumerate(names):
                    value, count = int(r[name+'_ns']), int(r[name+'_entries'])
                    require(value >= 0 and count >= 0, "negative CPU delta")
                    ns[j] += value
                    entries[j] += count
                    values[name] = value
                rows.append(values)
            require(ns == w['cpu_category_ns'] and entries == w['cpu_category_entries'],
                    "CPU category totals mismatch")
        require(next(reader, None) is None, "extra CPU category interval")
    start, end = report['slowest_window']
    report['peak_cpu_category_ms'] = {
        k: v/1e6 for k, v in rows[report['peak_refresh']-1].items()}
    report['slowest_window_cpu_category_ms_per_refresh'] = {
        k: sum(r[k] for r in rows[start-1:end])/(end-start+1)/1e6 for k in names}


SAMPLED_PHASES = ('draw_submit', 'vertex_orphan', 'stream_map', 'stream_unmap',
                  'uniform_upload', 'vertex_subimage', 'surface_download', 'surface_read_pixels')


def sampled_phases(windows):
    # These sparse, nested measurements are not additive. Report observations
    # without extrapolating CPU share to all calls or attributing driver waits.
    result = {}
    for phase in SAMPLED_PHASES:
        count, cpu, wall = 0, 0., 0.
        for w in windows:
            n = w[phase + '_samples']
            c = w[phase + '_sample_cpu_ms']
            t = w[phase + '_sample_wall_ms']
            failures = w[phase + '_sample_clock_failures']
            require(type(n) is int and n >= 0 and type(failures) is int and failures == 0
                    and all(type(x) in (int, float) and math.isfinite(x) and x >= 0 for x in (c, t))
                    and (n > 0 or c == t == 0), f'invalid {phase} samples')
            count += n
            cpu += c
            wall += t
        if count:
            result[phase] = dict(samples=count, sampled_cpu_ms=cpu, sampled_wall_ms=wall)
    require(result, 'missing phase CPU samples')
    return result


def thermal_samples(data, n, end):
    require((data/'thermal-start.txt').read_text().strip() == '0',
            'thermal start must be nominal')
    require(type(end) is int and end in (0, 1), 'invalid or elevated thermal end')
    history = data/'power-temp.txt'
    # The standard app records endpoints. Some diagnostic builds also
    # export thermal samples every 60 refreshes.
    if not history.exists():
        return dict(samples=None, first_fair_refresh=None)
    lines = history.read_text().splitlines()
    require(len(lines) == n // 60, 'incomplete thermal samples')
    first_fair = None
    for frame, line in enumerate(lines, 1):
        fields = line.split()
        require(len(fields) == 2 and fields[0] == str(frame * 60),
                'invalid thermal sample interval')
        require(fields[1] in ('0', '1'), f'invalid or elevated thermal state at {frame * 60}')
        if fields[1] == '1' and first_fair is None:
            first_fair = frame * 60
    return dict(samples=len(lines), first_fair_refresh=first_fair)


def _load_run(root, width):
    plan = read(root/'PLAN.json')
    data = root/'data'
    s = read(data/'benchmark-status.json')
    n = s['target_frames']
    require(type(n) is int and 0 < n <= 18000, "invalid target")
    required = dict(CARA_BENCHMARK_FRAMES=str(n), CARA_CPU_BACKEND='fastinterp',
                    CARA_PROFILE_GUEST_CPU_PERCENT='100', CARA_MAX_SPEED_PERCENT='100',
                    CARA_ADAPTIVE_GUEST_CPU='0', CARA_PROFILE_NO_ADAPTIVE_PRESENTATION='1',
                    CARA_BENCHMARK_CAPTURE='1', CARA_BENCHMARK_AUDIO='1',
                    CARA_BENCHMARK_INPUT_LOCK='1', CARA_PACED_BENCHMARK='1')
    require(required.items() <= plan.items(), "invalid fixed-speed plan")
    require(s['cpu_backend']=='fastinterp' and s['gpu_backend']=='native_gles3'
            and not s['jit'] and not s['software_renderer'] and s['paced']
            and s['bounded_frame_pacing'] and s['host_presentation_paced']
            and not s['adaptive_guest_cpu'] and s['guest_cpu_percent']==s['maximum_speed_percent']==100
            and s['frames']==s['host_presentation_submissions']==n and s['result_code']==0
            and s['paused_seconds']==s['host_presentation_coalesced']==0,
            "unexpected pacing, clock, backend or skipped presentation")
    require(plan.get("CARA_FASTINTERP_CACHE_ENTRIES", "16384") in ("16384", "32768"),
            "unexpected block cache capacity override")
    light = s.get('refresh_only', False)
    require(light is (plan.get('CARA_REFRESH_ONLY')=='1' and
                      'CARA_REFRESH_TIMING' not in plan and 'CARA_FRAME_TIMING' not in plan)
            and (light or plan.get('CARA_REFRESH_TIMING')=='1'), "timing mode mismatch")
    with (data/'refresh-timing.csv').open(newline='') as f:
        rows = csv.reader(f)
        require(next(rows, None)==['refresh','elapsed_ns'], "invalid CSV")
        times = []
        for i, (frame, ns) in enumerate(rows, 1):
            require(int(frame)==i and int(ns)>0, "missing, duplicate or invalid refresh")
            times.append(int(ns)/1e6)
    require(len(times)==n, "incomplete refresh CSV")
    require(math.isfinite(s['elapsed_seconds']) and s['elapsed_seconds'] > 0,
            "invalid elapsed time")
    report = summarize(times, width)
    a = read(data/'audio-status.json')
    require(a['callbacks']>0 and a['nonzero_frames']>0 and a['queue_running'] and
            not a['muted'] and not a['interrupted'] and a['last_error']==0,
            "inactive or interrupted audio")
    report.update(underruns=a['dsp_underrun_callbacks'], callbacks=a['callbacks'],
                  refresh_only=light, thermal_end=s.get('thermal_end'),
                  submitted_hz=n/s['elapsed_seconds'],
                  tuning={k:plan.get(k) for k in sorted(TUNING)})
    if plan.get('CARA_TEST_THERMAL_START') == '1':
        report['thermal'] = thermal_samples(data, n, report['thermal_end'])
    report['host_cpu_timing'] = plan.get('CARA_HOST_CPU_TIMING') == '1'
    report['probes'] = {k: plan.get(k) for k in sorted(PROBES)}
    require(all(plan.get(k, '0') in ('0', '1') for k in PROBES | SWITCHES),
            'invalid probe or pipeline switch or interpreter setting')
    for k in ('index_hits', 'index_bytes_avoided'):
        if k in s or plan.get(IDENTITY) == '1':
            require(type(s.get(k)) is int and s[k] >= 0, 'missing or invalid index counters')
            report[k] = s[k]
    traced = plan.get(PACE) == '1'
    require(traced or plan.get('CARA_TEST_MACH_WAIT') != '1', 'Mach wait requires pace trace')
    require(traced == (data/'pace-attribution.csv').is_file(), 'missing or unexpected pace trace')
    if traced:
        require(not light and plan.get('CARA_HITCH_BREAKDOWN') == '1'
                and plan.get('CARA_HOST_CPU_TIMING') == '1', 'pace trace requires host and hitch timing')
        report['pacing'] = pace_stats(data, times)
    categories = plan.get('CARA_CPU_CATEGORY_TIMING') == '1'
    require(not (light and categories), 'CPU categories require full timing')
    require(not (light and plan.get(PHASE_CPU) == '1'), 'phase CPU requires full timing')
    ledger = []
    if light:
        require(not (data/'frame-timing.json').exists(), "unexpected full timing report")
    if not light:
        timing = read(data/'frame-timing.json')
        require(timing['title_id']==s['title_id'] and timing['instrumented'] and
                not timing['uncapped'], "wrong timing report")
        require(timing.get('cpu_category_timing', False) is categories, 'CPU category mode mismatch')
        if categories:
            names = timing['cpu_category_names']
            require(names == ['others', 'cpu_execution_including_memory', 'hle_svc',
                              'gpu_command', 'dsp_hle_tick'], 'unknown CPU categories')
            totals = dict.fromkeys(names, 0)
        end = 0
        for w in timing['windows']:
            end += w['frames']
            require(w['frames']>0 and end==w['end_frame'] and w['guest_cpu_percent']==100,
                    "invalid guest window")
            if categories:
                ns, entries = w['cpu_category_ns'], w['cpu_category_entries']
                require(len(ns) == len(entries) == len(names)
                        and all(type(x) is int and x >= 0 for x in ns + entries)
                        and w['cpu_category_clock_failures'] == w['cpu_category_overflows'] == 0
                        and w['cpu_category_clock_reads'] == 2 * sum(entries) > 0,
                        'invalid CPU category sample')
                for name, value in zip(names, ns):
                    totals[name] += value
            ledger.append(tuple(w[k] for k in ('end_frame','guest_ticks','guest_core_ticks',
                                                'pica_command_lists','pica_draw_requests',
                                                'top_buffer_swaps')))
        require(end==n, "incomplete guest ledger")
        if plan.get(PHASE_CPU) == '1':
            report['phase_samples'] = sampled_phases(timing['windows'])
        if categories:
            if plan.get('CARA_HITCH_BREAKDOWN') == '1':
                check_categories(data, timing, times, report)
            report['cpu_category_ms_per_refresh'] = {k: v / n / 1e6 for k, v in totals.items()}
    identity = tuple(s[k] for k in ('title_id','internal_resolution_scale','presentation_mode',
                                     'host_presentation_clock','factor_3d_percent','new_3ds',
                                     'gpu_vertex_draws','gpu_vertices','cpu_vertex_draws'))
    return ({k:v for k,v in plan.items() if k not in DIAGNOSTICS | PROBES | TUNING},
            identity, ledger, report, times)


def load_run(root, width):
    return _load_run(root, width)[:4]


def capture(root, frame, final):
    folder = root/'data' if frame==final else root/'data'/f'parity-{frame}'
    meta = read(folder/'benchmark-frame.json')
    require(meta['frame']==frame and meta['format']=='RGBA8' and meta['origin']=='bottom_left'
            and meta['gl_error']==0 and (meta['width'],meta['height']) in
            [(400*i,480*i) for i in range(1,5)], "invalid stacked capture")
    raw = (folder/'benchmark-frame.rgba').read_bytes()
    require(len(raw)==meta['width']*meta['height']*4, "truncated capture")
    return meta, raw


def primer_inputs(root):
    # Read the pre-launch round trip, never the post-run cache. Do not include
    # game identifiers, shader sources or driver metadata in the output.
    folder = root/'check'/'cache'
    require(folder.is_dir() and not folder.is_symlink() and not folder.parent.is_symlink(),
            "missing primer input directory")
    files = list(folder.glob('*.cara-pso1'))
    require(len(files) == 1, "expected one verified primer archive")
    archive = files[0]
    hints = archive.with_name(archive.name+'.firstdraw1')
    require(set(folder.iterdir()) == {archive, hints}, "unexpected primer seed files")
    for file, limit in [(archive, 32*1024*1024), (hints, 28+128*38)]:
        require(file.is_file() and not file.is_symlink() and 0 < file.stat().st_size <= limit,
                "invalid primer seed")
    return archive.name, archive.read_bytes(), hints.read_bytes()


DRAW_FIELDS = (
    "core0_ticks", "core1_ticks", "core2_ticks", "core3_ticks", "guest_ticks",
    "pica_command_lists", "pica_draw_requests", "top_buffer_swaps", "gpu_vertex_draws",
    "cpu_vertex_draws", "gpu_vertices", "gpu_packed_input_draws",
)


# The first two clocks measure CPU consumption. The remaining scopes are
# elapsed intervals that may overlap or include waiting on the driver.
DRAW_COSTS = ('owner_cpu', 'process_cpu', 'draw_submit', 'stream_map', 'stream_unmap',
              'uniform_upload', 'draw_lut_upload', 'present')


UPLOAD_FIELDS = ('vertex_upload_bytes', 'vertex_upload_reused_bytes',
                 'vertex_gl_subimage_calls', 'vertex_upload_reused_textures')


def interval_stats(times, first):
    return dict(mean_ms=sum(times)/len(times),
                p99_ms=sorted(times)[math.ceil(len(times)*.99)-1],
                max_ms=max(times), peak_refresh=first+times.index(max(times)))


def draw_rows(root, times, ledger, report, verify_uploads=False, interval=None):
    cpu = {key: [] for key in DRAW_COSTS[:2]}
    uploads = dict.fromkeys(UPLOAD_FIELDS, 0)
    costs = dict.fromkeys(DRAW_COSTS, 0)
    windows = iter(ledger)
    window = next(windows)
    # The first eight fields are also reported independently for each guest window.
    sums = [0] * 8
    with (root/'data'/'hitch-breakdown.csv').open(newline='') as f:
        reader = csv.DictReader(f)
        fields = reader.fieldnames or []
        require(len(set(fields)) == len(fields), "duplicate draw column")
        for i, elapsed in enumerate(times, 1):
            row = next(reader, None)
            require(row and None not in row and int(row['refresh']) == i
                    and int(row['elapsed_ns']) / 1e6 == elapsed and row['refresh_step'] == '1'
                    and row['host_submissions'] == '1' and row['host_coalesced'] == '0'
                    and row['bookkeeping'] == '1', f"invalid draw interval at {i}")
            values = tuple(int(row[k]) for k in DRAW_FIELDS)
            require(min(values) >= 0, f"negative draw counter at {i}")
            sums = [a + b for a, b in zip(sums, values[:8])]
            require(window is not None and i <= window[0], 'invalid guest window boundary')
            if i == window[0]:
                require(sums == [*window[2], window[1], *window[3:]],
                        f"draw totals disagree with guest window at {i}")
                sums = [0] * 8
                window = next(windows, None)
            if report['host_cpu_timing']:
                for key in costs:
                    ns = int(row[key + '_ns'])
                    require(ns >= 0, f"negative {key} sample at {i}")
                    costs[key] += ns
                    if key in cpu:
                        cpu[key].append(ns/1e6)
            if verify_uploads:
                # The one-call-per-texture invariant is specific to this
                # pooled subimage path. Reject fallback and orphan uploads.
                require(row['vertex_upload_fallbacks'] == '0' and
                        row['vertex_gl_image_calls'] == row['vertex_storage_allocations'],
                        f"unsupported upload path at {i}")
                counters = tuple(int(row[k]) for k in UPLOAD_FIELDS)
                require(min(counters) >= 0, f"negative upload counter at {i}")
                for k, v in zip(UPLOAD_FIELDS, counters):
                    uploads[k] += v
                values += (sum(counters[:2]), sum(counters[2:]), int(row['vertex_storage_allocations']))
            yield values
        require(window is None, "incomplete draw windows")
        require(next(reader, None) is None, "extra draw interval")
    if verify_uploads:
        report['uploads'] = uploads
    if report['host_cpu_timing']:
        require(costs['owner_cpu'] and costs['process_cpu'], 'missing host CPU samples')
        report['cpu_timing'] = {key: interval_stats(samples, 1) for key, samples in cpu.items()}
        if interval is not None:
            first, last = interval
            window = slice(first-1, last)
            report['interval'] = dict(first=first, last=last,
                elapsed=interval_stats(times[window], first),
                **{key: interval_stats(samples[window], first) for key, samples in cpu.items()})
        report['cpu_ms_per_refresh'] = {k: costs[k] / len(times) / 1e6 for k in DRAW_COSTS[:2]}
        report['elapsed_ms_per_refresh'] = {k: costs[k] / len(times) / 1e6 for k in DRAW_COSTS[2:]}


def compare(reference, candidate, width=120, verify_uploads=False,
            require_thermal_history=False, interval=None):
    plan, key, ledger, before, baseline = _load_run(reference, width)
    other, other_key, other_ledger, after, trial = _load_run(candidate, width)
    require(plan==other and key==other_key, "plan, title, display or draw mismatch")
    counts = [r.get('thermal', {}).get('samples') for r in (before, after)]
    require(counts[0] == counts[1], 'thermal sample coverage mismatch')
    if require_thermal_history:
        require(all(counts), 'missing thermal history')
    if any(report['tuning']['CARA_TEST_MACH_WAIT'] == '1' for report in (before, after)):
        require('pacing' in before and 'pacing' in after, 'missing paired pace trace')
    if before['tuning'][PRIMER] != after['tuning'][PRIMER]:
        require(all(report['tuning'][k] == '1' for report in (before, after)
                    for k in ('CARA_IOS_PIPELINE_CACHE', 'CARA_IOS_PREDICTIVE_GLES')),
                'primer comparison requires predictive shader caching')
        require(primer_inputs(reference) == primer_inputs(candidate), 'primer inputs differ')
    compared = 0
    if interval is not None:
        require(len(interval) == 2 and all(type(i) is int for i in interval)
                and 1 <= interval[0] <= interval[1] <= len(baseline), 'invalid refresh interval')
        require(before['host_cpu_timing'] and after['host_cpu_timing'], 'interval needs host CPU timing')
    if interval is not None or verify_uploads or any(before['tuning'][k] != after['tuning'][k] for k in DRAW_SWITCHES):
        require(ledger and other_ledger and all(report['probes'][k] == '1'
                for report in (before, after)
                for k in ('CARA_HITCH_BREAKDOWN', 'CARA_RENDER_BOOKKEEPING_PROFILE')),
                'draw comparison requires full per-refresh bookkeeping')
        require(before['host_cpu_timing'] == after['host_cpu_timing'], 'host CPU probe mismatch')
        pairs = zip_longest(draw_rows(reference, baseline, ledger, before, verify_uploads, interval),
                            draw_rows(candidate, trial, other_ledger, after, verify_uploads, interval))
        for compared, (a, b) in enumerate(pairs, 1):
            require(a == b, f"draw ledger mismatch at {compared}")
    n = before['refreshes']
    start = int(plan['CARA_GLES_PARITY_START'])
    count = int(plan['CARA_GLES_PARITY_COUNT'])
    require(0 < start and 0 < count <= 120 and start+count <= n, "need intermediate checkpoint")
    for frame in [*range(start,start+count), n]:
        require(capture(reference, frame, n)==capture(candidate, frame, n),
                f"dual-screen mismatch at {frame}")
    if ledger and other_ledger:
        require(ledger==other_ledger, "guest ledger mismatch")
    # Independently selected maxima may describe entirely different scenes.
    # Compare both runs at each selected interval and at each peak refresh.
    for report, times in ((before, baseline), (after, trial)):
        report['at_reference_peak_ms'] = times[before['peak_refresh']-1]
        report['at_candidate_peak_ms'] = times[after['peak_refresh']-1]
        for label, source in (('reference', before), ('candidate', after)):
            start, end = source['slowest_window']
            window = times[start-1:end]
            report['at_' + label + '_window'] = dict(
                first=start, last=end, mean_ms=sum(window)/width,
                p99_ms=sorted(window)[math.ceil(width*.99)-1],
                above_native_budget=sum(t > BUDGET for t in window))
    return dict(draw_rows_compared=compared, guest_windows_compared=min(len(ledger),len(other_ledger)),
                captures_compared=count+1, reference=before, candidate=after)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('reference', type=Path)
    parser.add_argument('candidate', type=Path)
    parser.add_argument('--verify-uploads', action='store_true',
                        help='check per-refresh pooled upload bytes and texture counts including reuse')
    parser.add_argument('--require-thermal-history', action='store_true',
                        help='require nominal start and samples every 60 refreshes on both sides')
    parser.add_argument('--interval', nargs=2, type=int, metavar=('FIRST', 'LAST'),
                        help='compare wall and CPU time over an inclusive range, checking the full run')
    parser.add_argument('--width', type=int, default=120)
    try:
        print(json.dumps(compare(**vars(parser.parse_args())), indent=2))
    except (KeyError, ValueError, TypeError, OSError, csv.Error, ZeroDivisionError) as error:
        parser.error(str(error))
