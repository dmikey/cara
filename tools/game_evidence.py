#!/usr/bin/env python3
"""Build offline compatibility reports from opt-in, local test results."""
import argparse
import csv
import json
import math
import re
from pathlib import Path

DB = Path(__file__).resolve().parents[1] / 'emulator/src/ios/GameEvidence.json'


def require(ok, reason):
    if not ok:
        raise ValueError(reason)


def timing(values):
    require(values and all(type(x) in (float, int) and math.isfinite(x) and x > 0 for x in values), 'bad timing')
    ordered = sorted(values)
    return dict(p50=ordered[math.ceil(.50*len(values))-1], p99=ordered[math.ceil(.99*len(values))-1],
                worst=max(values), worst_offset=values.index(max(values)))


def read(folder, name):
    return json.loads((folder / ('native-' + name + '.json')).read_bytes())


def profile(folder, hardware, scene):
    log = (folder / 'log/emulator.log').read_text(errors='replace')
    ids = set(re.findall(r'Program ID: ([0-9a-fA-F]{16})\b', log))
    require(len(ids) == 1, 'ambiguous program')
    title = ids.pop().upper()
    require(title.startswith('00040000'), 'not an application')
    rev = re.search(r'Cara Version: .*?\| (?:[\w.\/-]+-)?([0-9a-f]{7,40}(?:-dirty)?)\b', log)
    require(rev and 'Render.OpenGL' in log, 'unknown build or renderer')
    settings = read(folder, 'settings')
    a, b = [read(folder, 'benchmark-' + pos + '-profile') for pos in ('before','after')]
    require(a['source_fingerprint'] == b['source_fingerprint'] and re.fullmatch('[a-f0-9]{64}', b['source_fingerprint']), 'mixed source')
    require(a['gpu_complete_boundary'] and b['gpu_complete_boundary'], 'incomplete interval')
    require(a['guest_cpu_effective_percent'] == b['guest_cpu_effective_percent'] == settings['guest_cpu_percent'], 'guest clock changed')
    count = b['frame'] - a['frame']
    require(count > 0, 'empty window')
    def delta(key, counter=False):
        x, y = (a['counters'], b['counters']) if counter else (a, b)
        if x.get(key) is None or y.get(key) is None:
            return None
        v = (y[key] - x[key]) * (1000 if counter else 1e-6) / count
        require(math.isfinite(v) and v >= 0, 'invalid delta')
        return round(v, 4)
    record = dict(revision=rev[1], source=b['source_fingerprint'], hardware=hardware, scene=scene,
                  renderer='GLES' if settings['use_gles'] else 'OpenGL',
                  cpu='JIT' if settings['use_cpu_jit'] else 'Interpreter',
                  clock=settings['guest_cpu_percent'], first=a['frame']+1, intervals=count,
                  wall_ms=delta('steady_wall_ns'), thread_ms=delta('thread_cpu_ns'),
                  process_ms=delta('process_cpu_ns'), gpu_wait_ms=delta('gpu_wait_seconds', True),
                  submission_ms=delta('draw_submit_seconds', True), gpu_ms=None,
                  peak_mib=None, pacing=None, cache='unknown', shader_ms=None,
                  boot='refreshes observed', gameplay='untested', top='unverified', bottom='unverified',
                  recommendation=None, regression=None)
    require(record['wall_ms'] and read(folder,'end-gl-error')['passed'] is True, 'failed GL check')
    marks = folder / 'native-refresh-marks.csv'
    if marks.exists():
        with marks.open() as stream:
            samples = list(csv.DictReader(stream))
        if samples and samples[-1]['frame']=='peak_rss_bytes':
            peak = int(samples.pop()['steady_wall_ns'])
            require(peak > 0, 'invalid peak RSS')
            record['peak_mib'] = round(peak / 1048576, 1)
        require([int(x['frame']) for x in samples] == list(range(a['frame']+1,b['frame'])), 'missing or duplicate mark')
        ns = [a['steady_wall_ns']] + [int(x['steady_wall_ns']) for x in samples] + [b['steady_wall_ns']]
        record['pacing'] = timing([(y-x)/1e6 for x,y in zip(ns,ns[1:])])
    return title, record


def enrich(row, evidence):
    # Only explicit replay evidence can establish pixel parity or gameplay.
    for field in ('top', 'bottom', 'gameplay', 'boot'):
        if field in evidence:
            require(evidence[field] in ('pass', 'fail'), field)
            row[field] = evidence[field]
    for field in ('peak_mib','gpu_ms','shader_ms'):
        if field in evidence:
            value = evidence[field]
            require(type(value) in (int,float) and math.isfinite(value) and value >= 0, field)
            row[field] = value
    if 'refresh_ms' in evidence:
        require(len(evidence['refresh_ms']) == row['intervals'], 'pacing window mismatch')
        row['pacing'] = timing(evidence['refresh_ms'])
    if 'cache' in evidence:
        require(evidence['cache'] in ('cold','warm'), 'cache')
        row['cache'] = evidence['cache']
    if 'control' in evidence:
        require(re.fullmatch('[a-f0-9]{64}', evidence['control']), 'control')
        row['control'] = evidence['control']


def compare(old, new):
    # Control digest covers revision of game, initial state, inputs, GPU workload,
    # settings, display capture schedule, OS, driver and test procedure.
    if any(row['revision'].endswith('-dirty') for row in (old,new)):
        return None
    if not new.get('control') or new['cache']=='unknown' or old['revision']==new['revision']:
        return None
    for key in ('control','scene','hardware','cpu','renderer','clock','cache','first','intervals'):
        if old.get(key) != new[key]:
            return None
    flags = [k for k in ('boot','gameplay','top','bottom') if old[k]=='pass' and new[k]=='fail']
    if new['wall_ms'] > old['wall_ms']*1.10:
        flags.append('mean')
    if old['pacing'] and new['pacing'] and new['pacing']['p99'] > old['pacing']['p99']*1.10:
        flags.append('p99')
    return dict(previous=old['revision'], review=flags)


def add(db, title, row):
    history = db.setdefault(title, [])
    for old in reversed(history):
        if old == row or dict(old, regression=None) == row:
            return
        diff = compare(old, row)
        if diff is not None:
            row['regression'] = diff
            break
    if row not in history:
        history.append(row)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('path', type=Path)
    p.add_argument('--database', type=Path, default=DB)
    p.add_argument('--hardware', required=True)
    p.add_argument('--scene', required=True)
    p.add_argument('--evidence', type=Path)
    args = p.parse_args()
    for token in (args.scene, args.hardware):
        require(re.fullmatch(r'[A-Za-z0-9_,.-]{1,48}', token), 'use a short public identifier')
    db = json.loads(args.database.read_bytes()) if args.database.exists() else {}
    if (args.path / 'performance.csv').exists():
        require(not args.evidence, 'one evidence file per window')
        with (args.path/'performance.csv').open() as f:
            for item in csv.DictReader(f):
                if item['run'] not in ('profile','archive-profile'):
                    continue
                folder = args.path/'runs'/item['run']/f"{int(item['id']):03}"
                try:
                    title, row = profile(folder,args.hardware,args.scene)
                    require(row['intervals']==int(item['refreshes']), 'window mismatch')
                    add(db,title,row)
                except (OSError,KeyError,ValueError) as error:
                    print('Skipped', folder.name, error)
    else:
        title, row = profile(args.path,args.hardware,args.scene)
        if args.evidence:
            extra = json.loads(args.evidence.read_bytes())
            for key, value in dict(title=title, revision=row['revision'], scene=args.scene,
                                   hardware=args.hardware,first=row['first'],intervals=row['intervals']).items():
                require(extra[key]==value, 'wrong evidence '+key)
            enrich(row, extra)
        add(db,title,row)
    require(db, 'no usable profiles')
    temp = args.database.with_suffix('.tmp')
    temp.write_text(json.dumps(db,sort_keys=True,indent=2,allow_nan=False)+'\n')
    temp.replace(args.database)
    print(len(db), 'titles,', sum(map(len,db.values())), 'windows')


if __name__ == '__main__':
    main()
