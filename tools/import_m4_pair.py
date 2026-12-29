#!/usr/bin/env python3
"""Import two Games14 M4 replays. The operator classifies the scene from both LCDs.

Cold/warm concerns Cara's local pipeline restore only. The driver cache is retained.
A matched replay is not proof of rendering accuracy or of completed gameplay.
"""
import argparse
import csv
import hashlib
import json
import math
from pathlib import Path
import re
from statistics import mean

from game_evidence import add, require, timing

LEDGER = ('end_frame', 'frames', 'guest_ticks', 'guest_core_ticks', 'guest_pc',
          'pica_command_lists', 'pica_draw_requests', 'pica_post_irq_submissions',
          'pica_post_irq_writes', 'pica_post_irq_draw_requests', 'pica_post_irq_jumps',
          'top_buffer_swaps')
PLAN = dict(CARA_CPU_BACKEND='fastinterp', CARA_PROFILE_GUEST_CPU_PERCENT='100',
            CARA_PROFILE_NO_ADAPTIVE_PRESENTATION='1', CARA_ADAPTIVE_GUEST_CPU='0',
            CARA_MAX_SPEED_PERCENT='100', CARA_PACED_BENCHMARK='1', CARA_BENCHMARK_AUDIO='1',
            CARA_BENCHMARK_INPUT_LOCK='1', CARA_BENCHMARK_CAPTURE='1', CARA_REFRESH_TIMING='1',
            CARA_HOST_CPU_TIMING='1', CARA_CPU_CATEGORY_TIMING='0', CARA_GLES_PARITY_COUNT='1',
            CARA_IOS_PIPELINE_CACHE='1')


def read(path):
    return json.loads(path.read_bytes())


def lcd(folder, frame, final):
    stem = 'benchmark-frame' if final else f'parity-{frame}-benchmark-frame'
    layout = read(folder / (stem + '.json'))
    require(layout['frame'] == frame and layout['gl_error'] == 0 and
            layout['format'] == 'RGBA8' and layout['origin'] == 'bottom_left' and
            (layout['width'], layout['height']) == (400, 480), 'wrong capture')
    data = (folder / (stem + '.rgba')).read_bytes()
    require(len(data) == 400 * 480 * 4, 'truncated LCDs')
    # Keep the hashes private and exclude the lower panel's two 40-pixel borders.
    top = data[240*1600:]
    bottom = b''.join(data[y*1600+160:y*1600+1440] for y in range(240))
    def panel(pixels):
        # A transition can be uniformly dark. Never grant parity on two blank
        # captures alone. Ignore alpha when checking for visible detail.
        detail = any(channel.count(channel[:1]) != len(channel)
                     for channel in (pixels[i::4] for i in range(3)))
        return hashlib.sha256(pixels).digest(), detail
    return dict(top=panel(top), bottom=panel(bottom))


def cache_info(log, mode, checkpoint=False):
    require('Cara iOS local pipeline cache enabled' in log, 'cache disabled')
    restored = re.findall(r'Cara iOS prewarm: (\d+) binary hits, (\d+) source links, (\d+) us', log)
    predicted = re.findall(r'GLES prediction: (\d+) linked', log)
    if mode == 'cold':
        require(not restored and not predicted, 'cold run restored pipelines')
        return 0, None
    # Checkpoint restore initializes GLES twice. Keep the per-pass count and
    # charge both startup costs. Never collapse different cache populations.
    if checkpoint and len(restored) == 2 and not predicted:
        passes = log.split('GL_RENDERER: Apple M4 GPU')
        require(len(passes)==3 and all(x.count('Cara iOS prewarm:')==1 for x in passes[1:])
                and restored[0][:2] == restored[1][:2], 'inconsistent checkpoint restores')
        restored = [(*restored[0][:2], sum(int(r[2]) for r in restored))]
    require(len(restored) + len(predicted) == 1, 'missing or ambiguous warm restore')
    if predicted:
        count, ms = int(predicted[0]), None
    else:
        hits, links, us = map(int, restored[0])
        count, ms = hits + links, us / 1000
    require(count > 0, 'empty warm restore')
    return count, ms


def read_run(folder, title, mode, scene, first):
    plan = read(folder/'plan.json')
    require(all(plan.get(k) == v for k, v in PLAN.items()), 'unexpected test configuration')
    n, mid, period = (int(plan[k]) for k in ('CARA_BENCHMARK_FRAMES', 'CARA_GLES_PARITY_START',
                                            'CARA_TIMING_WINDOW_FRAMES'))
    require(0 < first <= mid < n and period > 0 and (first-1) % period == 0,
            'select an aligned interval covering both captures')
    # main.mm gives the legacy A and Start scripts exclusive ownership of
    # those buttons for the entire replay, even outside their press windows.
    buttons = {segment.rsplit(':', 1)[-1]
               for segment in plan.get('CARA_TEST_BUTTON_SEGMENTS', '').split(',')}
    require('button_a' not in buttons or not plan.get('CARA_TEST_PRESS_A_FRAMES'),
            'A segments ignored by legacy A script')
    require('button_start' not in buttons or not int(plan.get('CARA_TEST_HOLD_START_FRAME') or 0),
            'Start segments ignored by legacy Start script')
    status = read(folder/'benchmark-status.json')
    runtime = read(folder/'runtime-status.json')
    report = read(folder/'frame-timing.json')
    log = (folder/'emulator.log').read_text(errors='replace')
    require('GL_RENDERER: Apple M4 GPU' in log and
            {x.upper() for x in re.findall(r'Program ID: ([0-9A-Fa-f]{16})', log)} == {title},
            'title or hardware mismatch')
    require(all(x['title_id'] == int(title, 16) and x['cpu_backend'] == 'fastinterp'
                for x in (status, runtime, report)), 'wrong title or backend')
    require(status['frames'] == status['target_frames'] == runtime['frame'] ==
            status['host_presentation_submissions'] == n and status['result_code'] == 0 and
            status['paused_seconds'] == 0 and status['host_presentation_coalesced'] == 0 and
            status['gpu_backend'] == 'native_gles3' and status['internal_resolution_scale'] == 1 and
            status['paced'] and not status['jit'] and not status['software_renderer'] and
            not report['uncapped'] and not report['cpu_category_timing'] and
            status['rom_filename'] == report['rom_filename'] and
            not read(folder/'audio-status.json')['muted'], 'invalid benchmark status')
    require(all(x['guest_cpu_percent'] == x['maximum_speed_percent'] == 100 and
                not x['adaptive_guest_cpu'] for x in (runtime,status)), 'unexpected clock')
    fingerprint, revision = runtime['engine_build_fingerprint'], runtime['engine_revision']
    require(fingerprint == report['engine_build_fingerprint'] and re.fullmatch('[a-f0-9]{64}', fingerprint)
            and revision == report['engine_revision'] and re.fullmatch('[a-f0-9]{40}', revision),
            'invalid engine identity')
    count, prewarm = cache_info(log, mode, plan.get('CARA_PROFILE_LOAD') == '1')
    with (folder/'refresh-timing.csv').open() as stream:
        samples = list(csv.DictReader(stream))
    require(len(samples) == n and all(int(x['refresh']) == i for i,x in enumerate(samples,1)),
            'skipped or duplicated refresh')
    spans = [int(x['elapsed_ns']) / 1e6 for x in samples]
    require(min(spans) > 0, 'bad timing')
    windows = report['windows']
    ledger = []
    offset = 0
    for window in windows:
        end = min(offset+period,n)
        require(offset < end and window['end_frame'] == end and window['frames'] == end-offset and
                window['guest_cpu_percent'] == 100 and window['host_cpu_timing'] and
                abs(window['mean_ms']-mean(spans[offset:end])) < .00001, 'invalid timing window')
        require(all(type(window[k]) is int and window[k]>=0 for k in LEDGER
                    if k not in ('guest_core_ticks','guest_pc')) and
                all(isinstance(window[k], list) and len(window[k])==4 and
                    all(type(v) is int and v >= 0 for v in window[k]) for k in ('guest_core_ticks','guest_pc')),
                'incomplete guest ledger')
        ledger.append(tuple(window[k] for k in LEDGER))
        offset = end
    require(offset == n, 'incomplete window coverage')
    selected = [x for x in windows if x['end_frame'] >= first]
    whole = dict(intervals=n, wall_ms=round(mean(spans),6), pacing=timing(spans))
    spans = spans[first-1:]

    def measure(metric, total=False):
        vals = [w[metric + '_ms_per_frame'] for w in selected]
        require(all(math.isfinite(v) and v >= 0 for v in vals), metric)
        value = sum(v*w['frames'] for v,w in zip(vals,selected))
        return round(value if total else value/len(spans), 6)

    row = dict(revision=revision[:8],source=fingerprint,hardware='iPad16,3',renderer='GLES',
               cpu='FastInterp',scale=1,clock=100,first=first,intervals=len(spans),scene=scene,
               cache=mode,restored_programs=count,prewarm_ms=prewarm,wall_ms=round(mean(spans),6),
               pacing=timing(spans),thread_ms=measure('emulation_thread_cpu'),
               process_ms=measure('process_cpu'),gpu_ms=None,gpu_wait_ms=measure('gpu_wait'),
               submission_ms=measure('draw_submit'),shader_ms=measure('shader_compile',True),
               peak_mib=None,end_footprint_mib=round(runtime['physical_footprint_bytes']/1048576,2),
               thermal_state=runtime['thermal_state'],boot='refreshes observed',
               checkpoints=[mid,n],recommendation=None,regression=None)
    row['from_checkpoint'] = 'CARA_PROFILE_LOAD' in plan
    if first > 1:
        row['full_replay'] = whole
    # Include the exact rolling tail as well as the aligned diagnostic window.
    # Driver submission can block even when explicit waits report zero.
    if len(spans) >= 120:
        rolling = sum(spans[:120])
        peak, start = rolling, first
        for offset in range(120, len(spans)):
            rolling += spans[offset] - spans[offset-120]
            if rolling > peak:
                peak, start = rolling, first+offset-119
        row['slowest_120'] = dict(first=start, mean_ms=round(peak/120,6))
    worst = first + row['pacing']['worst_offset']
    group = next(w for w in selected if w['end_frame']>=worst)
    row['worst_window'] = dict(first=group['end_frame']-group['frames']+1,
        last=group['end_frame'], submission_ms=group['draw_submit_ms_per_frame'],
        shader_ms=group['shader_compile_ms_per_frame'],
        thread_ms=group['emulation_thread_cpu_ms_per_frame'])
    identity = (plan, fingerprint, revision, status['rom_filename'], status['new_3ds'],
                status['presentation_mode'], status['factor_3d_percent'], runtime['host_physical_memory_bytes'])
    panels = [lcd(folder,mid,False),lcd(folder,n,True)]
    return identity, ledger, panels, row


def pair(cold,warm,title,scene,first,confirmed_input):
    require(re.fullmatch('00040000[0-9A-F]{8}',title), 'invalid title ID')
    require(cold.resolve()!=warm.resolve(), 'identical replay folder')
    require(scene in ('startup','gameplay') and confirmed_input == (scene=='gameplay'),
            'gameplay needs manual confirmation of interactive input in both runs')
    runs = [read_run(folder,title,mode,scene,first) for folder,mode in ((cold,'cold'),(warm,'warm'))]
    a,b = runs
    require(a[0] == b[0], 'plans, builds or devices differ')
    # Keep the full replay as the qualification gate. Record where two
    # replays diverge even when they converge before the measured scene.
    differences = {}
    for left, right in zip(a[1], b[1]):
        for field, x, y in zip(LEDGER, left, right):
            if x != y:
                differences.setdefault(field, []).append(left[0])
    same = a[1] == b[1]
    matches = {name: all(x[name] == y[name] for x, y in zip(a[2], b[2])) and
               any(x[name][1] for x in a[2]) for name in ('top','bottom')}
    rows = []
    for _, _, images, row in runs:
        row['uniform_panels'] = {side: [f for f, image in zip(row['checkpoints'], images)
                                       if not image[side][1]] for side in matches}
        row['matched_workload'] = same
        if differences:
            row['mismatched_window_ends'] = differences
        if not same or not all(matches.values()):
            row['identical_lcd_frames'] = {
                panel: [frame for frame, left, right in zip(row['checkpoints'], a[2], b[2])
                        if left[panel][1] and left[panel] == right[panel]]
                for panel in matches
            }
        for panel, ok in matches.items():
            row[panel] = 'matched pair' if same and ok else 'unverified'
        row['gameplay'] = ('pass' if same and all(matches.values()) else 'unverified') if confirmed_input else 'untested'
        rows.append(row)
    return rows


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for flag in ('cold','warm','database'):
        parser.add_argument('--'+flag,type=Path,required=True)
    parser.add_argument('--title',required=True,type=str.upper)
    parser.add_argument('--scene',required=True,choices=('startup','gameplay'))
    parser.add_argument('--first',type=int,default=1)
    parser.add_argument('--confirmed-input',action='store_true')
    args=parser.parse_args()
    require(read(args.cold.parent/'details.json')['result']['hardwareProperties']['productType']=='iPad16,3'
            and args.cold.parent.resolve()==args.warm.parent.resolve(), 'expected shared M4 test root')
    rows=pair(args.cold,args.warm,args.title,args.scene,args.first,args.confirmed_input)
    db=read(args.database) if args.database.exists() else {}
    for row in rows:
        add(db,args.title,row)
    tmp=args.database.with_suffix('.tmp')
    tmp.write_text(json.dumps(db,sort_keys=True,indent=2,allow_nan=False)+'\n')
    tmp.replace(args.database)
    print(json.dumps(rows,indent=2))


if __name__ == '__main__':
    main()
