"""Read retained counters/stacks only; never launch or alter the emulator."""
import collections
import hashlib
import json
import statistics
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

sys.dont_write_bytecode = True
R = Path('/Volumes/Fast/CaraBuild/cara-m1-metal-results-20261127.noindex')
RESULT = R / 'native-segments-ledger-matched-1/RESULT.json'


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def read(path):
    assert path.stat().st_size < 32 * 2**20
    return json.loads(path.read_text())


def mean(rows, key):
    return statistics.mean(row[key] for row in rows)


def counter_case(case):
    q = case['task_counters']['roi']
    assert case['passed'] and case['exit'] == 0 and case['group_empty'] and not case['cleanup']
    assert (q['first'], q['last'], q['refreshes']) == (2400, 2800, 400)
    frames = case['thread_cpu']['frames']
    a = {v['thread_id']: v for v in frames['2400']}
    b = {v['thread_id']: v for v in frames['2800']}
    owner = frames['2400'][0]['owner_id']
    assert owner == frames['2800'][0]['owner_id'] and owner in a and owner in b
    live = []
    for tid in sorted(a.keys() & b.keys()):
        assert a[tid]['available'] == b[tid]['available'] == 1
        user = (b[tid]['user_ns'] - a[tid]['user_ns']) / 400e6
        system = (b[tid]['system_ns'] - a[tid]['system_ns']) / 400e6
        assert min(user, system) >= 0
        live.append(dict(tid=tid, name=b[tid]['name'], owner=tid == owner,
                         user_ms=user, system_ms=system, total_ms=user + system))
    o = next(v for v in live if v['owner'])
    process = q['ledger_process_cpu_ms_per_refresh']
    assert abs(q['task_cpu_ms_per_refresh'] - process) < .0001
    assert abs(o['total_ms'] - q['owner_cpu_ms_per_refresh']) < .0001
    gone = sorted(a.keys() - b.keys())
    born = sorted(b.keys() - a.keys())
    residual = process - sum(v['total_ms'] for v in live)
    audio = sum(v['total_ms'] for v in live
                if v['name'].startswith(('SDLAudio', 'AQConverterThread', 'com.apple.audio.')))
    return dict(process_ms=process, owner_ms=q['owner_cpu_ms_per_refresh'],
                nonowner_including_exited_ms=process - q['owner_cpu_ms_per_refresh'],
                user_ms=q['user_cpu_ms_per_refresh'], system_ms=q['system_cpu_ms_per_refresh'],
                owner_thread_user_ms=o['user_ms'], owner_thread_system_ms=o['system_ms'],
                approximate_nonowner_system_ms=q['system_cpu_ms_per_refresh'] - o['system_ms'],
                audio_live_ms=audio, instructions=q['instructions_per_refresh'],
                cycles=q['cycles_per_refresh'], p_cpu_fraction=q['p_cpu_fraction'],
                live_threads=sorted(live, key=lambda v: -v['total_ms']),
                gone_tids=gone, born_tids=born,
                process_minus_live_threads_ms=residual,
                residual_scope='Includes exited/new/unavailable lifetimes and sequential snapshot skew; not assigned to a named worker.')


def profile(backend, binding):
    folder = R / 'ledger-cpu-poi-profile-1' / backend
    gate = read(folder / 'TRACE-GATE.json')
    roi = read(folder / 'CPU-ROI.json')
    result = read(folder / 'RESULT.json')
    assert sha(folder / 'CPU-ROI.json') == binding['roi_sha256']
    assert sha(folder / 'TRACE-GATE.json') == binding['trace_gate_sha256']
    assert sha(folder / 'RESULT.json') == binding['result_sha256']
    assert gate['passed'] and result['passed'] and gate['record_waiting_threads'] is False
    assert gate['kernel_callstacks'] is False
    path = folder / 'export-1/samples.xml'
    assert path.stat().st_size < 32 * 2**20
    before = sha(path)
    root = ET.parse(path).getroot()
    ids = {e.attrib['id']: e for e in root.iter() if 'id' in e.attrib}

    def resolve(e):
        steps = 0
        while e is not None and 'ref' in e.attrib:
            e = ids[e.attrib['ref']]
            steps += 1
            assert steps < 16
        return e

    def num(e):
        return int(resolve(e).text)

    threads = {}
    selected = 0
    start, end = gate['marker_times_ns']['2400'], gate['marker_times_ns']['2800']
    rows = 0
    for node in root.findall('node'):
        schema = node.find('schema')
        if schema is None or schema.attrib.get('name') != 'time-profile':
            continue
        columns = [c.findtext('mnemonic') for c in schema]
        for row in node.findall('row'):
            rows += 1
            assert rows <= 1_000_000
            c = dict(zip(columns, row))
            if num(resolve(c['process']).find('pid')) != gate['native_pid']:
                continue
            if not start <= num(c['time']) < end or resolve(c['thread-state']).text != 'Running':
                continue
            t = resolve(c['thread'])
            tid = num(t.find('tid'))
            frames = [resolve(f) for f in resolve(c['stack']).findall('frame')]
            names = [f.attrib.get('name', '<unresolved>') for f in frames]
            w = num(c['weight'])
            assert 0 < w <= 1_000_000_000
            tr = threads.setdefault(tid, dict(weight=0, samples=0, stacks=collections.Counter(),
                                            leaves=collections.Counter(), submission_weight=0,
                                            iokit_boundary_weight=0))
            tr['weight'] += w
            tr['samples'] += 1
            tr['stacks'][tuple(names)] += w
            tr['leaves'][names[0] if names else '<unresolved>'] += w
            if any('_submitAvailableCommandBuffers' in n or 'IOGPUCommandQueueSubmitCommandBuffers' in n for n in names):
                tr['submission_weight'] += w
            if names and names[0] == 'iokit_user_client_trap':
                tr['iokit_boundary_weight'] += w
            selected += 1
    assert selected == gate['roi_sample_count'] == roi['sample_count']
    assert sum(v['weight'] for v in threads.values()) == roi['sample_weight_ns']
    assert sha(path) == before
    counter = counter_case(result['case'])
    counters_by_tid = {v['tid']: v for v in counter['live_threads']}
    out = []
    for tid, tr in sorted(threads.items(), key=lambda v: -v[1]['weight']):
        expected = roi['threads'][str(tid)]
        assert expected['sample_count'] == tr['samples'] and expected['sample_weight_ns'] == tr['weight']
        out.append(dict(tid=tid, owner=tid == gate['owner_thread_id'],
                        running_samples=tr['samples'], sample_weight_ns=tr['weight'],
                        submission_sample_weight_ns=tr['submission_weight'],
                        iokit_boundary_sample_weight_ns=tr['iokit_boundary_weight'],
                        measured_thread_counters=counters_by_tid.get(tid),
                        top_leaves=[dict(symbol=k, weight_ns=w) for k, w in tr['leaves'].most_common(5)],
                        top_stacks=[dict(symbols=list(k), weight_ns=w) for k, w in tr['stacks'].most_common(3)]))
    return dict(source_revision=result['revision'], xml_sha256=before,
                roi_summary_sha256=sha(folder / 'CPU-ROI.json'), selected_samples=selected,
                threads=out, counter_case=counter,
                limits='Older6f retained diagnostic. Its process-local IDs cannot be matched to8ff quiet-run IDs. Kernel internals and waiting threads were not sampled. Sample weights are not measured API/kernel durations.')


def main():
    assert len(sys.argv) == 2
    output = Path(sys.argv[1])
    assert not output.exists()
    assert sha(RESULT) == '6e5107ca46fd370486f139a848e304355a874a48022b696ea05fc03b6e46bb17'
    original = read(RESULT)
    assert original['passed']
    cases = {k: counter_case(v) for k, v in original['cases'].items()}
    off = [cases['metal-off-1'], cases['metal-off-2']]
    on = [cases['metal-on-1'], cases['metal-on-2']]
    gl = [cases['gl-first'], cases['gl-final']]
    fields = ['process_ms', 'owner_ms', 'nonowner_including_exited_ms', 'user_ms',
              'system_ms', 'owner_thread_user_ms', 'owner_thread_system_ms',
              'approximate_nonowner_system_ms', 'audio_live_ms', 'instructions', 'cycles', 'p_cpu_fraction']
    means = {name: {k: mean(rows, k) for k in fields} for name, rows in [('off', off), ('on', on), ('gl', gl)]}
    delta = {k: means['on'][k] - means['off'][k] for k in fields}
    assert abs(delta['process_ms'] - delta['owner_ms'] - delta['nonowner_including_exited_ms']) < 1e-9
    gap = {k: means['on'][k] - means['gl'][k] for k in fields}
    assert abs(gap['process_ms'] - gap['user_ms'] - gap['system_ms']) < .0001
    prior = read(R / 'POST-LEDGER-CPU-ATTRIBUTION.json')
    profiles = {k: profile(k, prior['cases'][k]) for k in ['metal', 'gl']}
    out = dict(passed=True, kind='RETAINED_COUNTER_AND_STACK_ANALYSIS_ONLY',
               original_result_sha256=sha(RESULT), cases=cases, means=means,
               on_minus_off=delta, metal_on_minus_gl=gap,
               original_acceptance_unchanged=original['metrics']['process_cpu_ms_per_refresh'],
               profiles=profiles,
               conclusions=[
                   'Most owner CPU saving appears in total process mean; only the nonowner difference offsets it. The strict beyond-repeat-drift gate still fails.',
                   'Task user/system counters locate the larger Metal/OpenGL gap in extra kernel CPU, offset by lower task user CPU; this does not identify kernel internals.',
                   'The older retained running stacks can identify IOGPU submission worker roles within that same recording only. They cannot causally assign the newer ON/OFF kernel delta.',
                   'The vanished ON2 thread stays charged to process CPU; do not discard it or mistake live-thread subtotal for full nonowner CPU.'
               ],
               limits='No new native run, profiler, counters, hooks, compiler, cache change, API timing or default promotion. User/system and thread snapshots are sequential, so fine splits carry small read skew. No claim of moving or eliminating GPU waits.')
    output.write_text(json.dumps(out, indent=2) + '\n')
    print('PASS retained CPU accounting and thread-role attribution; no native work')


if __name__ == '__main__':
    main()
