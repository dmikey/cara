#!/usr/bin/env python3
"""Measure repeatable hot blocks from local CaraInterp snapshots, outside gameplay."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import tempfile

SCHEMA = 1
LIMIT = 256


def digest(value):
    data = json.dumps(value, sort_keys=True, separators=(',', ':')).encode()
    return hashlib.sha256(data).hexdigest()


def census(snapshot, game_revision, engine_revision, hardware):
    """Only complete, unambiguous blocks contribute. Never persist source bytes or PCs."""
    if not all(isinstance(v, str) and v.strip() for v in
               (game_revision, engine_revision, hardware, snapshot.get('source_fingerprint'))):
        raise ValueError('missing profile identity')
    cores = sorted(snapshot['cores'], key=lambda c: c['core'])
    if [c['core'] for c in cores] != list(range(4)):
        raise ValueError('expected four core records')
    config = [{k: v for k, v in c.items() if k.endswith('_enabled') or
               k in ('decoded_inst_bytes', 'cache_owned_bytes')} for c in cores]
    identity = digest([SCHEMA, game_revision, engine_revision, hardware,
                       snapshot['source_fingerprint'], config])
    weights = {}
    total = 0
    for core in cores:
        total += core['resident_executions']
        for b in core['blocks']:
            size = b['end_pc'] - b['pc']
            count = b['executions']
            if type(count) is not int or not 0 < count <= 0xffffffff:
                raise ValueError('invalid execution count')
            if not (0 < size <= 256 and size == len(b['source_bytes']) and
                    size % (2 if b['thumb'] else 4) == 0 and b['opcodes']):
                continue
            raw = bytes(b['source_bytes'])
            key = digest([identity, core['core'], b['thumb'], b['pc'], raw.hex(), b['opcodes']])
            if key in weights:
                raise ValueError('duplicate block')
            weights[key] = count
    if total <= 0 or sum(weights.values()) > total:
        raise ValueError('invalid resident totals')
    return identity, total, weights


def update(path, snapshot, game_revision, engine_revision, hardware, learn=True):
    identity, total, weights = census(snapshot, game_revision, engine_revision, hardware)
    path = path / (identity + '.caraheat')
    prior = {}
    try:
        with path.open('rb') as stream:
            data = stream.read(65537)
        if len(data) <= 65536:
            record = json.loads(data)
            if (isinstance(record, dict) and record.get('schema') == SCHEMA and
                    record.get('identity') == identity and isinstance(record.get('heat'), dict)
                    and len(record['heat']) <= LIMIT and record.get('check') == digest(record['heat'])
                    and all(len(k) == 64 and all(c in '0123456789abcdef' for c in k)
                            and type(v) is int and 0 < v <= 0xffffffff
                            for k, v in record['heat'].items())):
                prior = record['heat']
    except (FileNotFoundError, ValueError, RecursionError):
        pass
    hits = prior.keys() & weights.keys()
    result = dict(entries=len(weights), prior=len(prior), matches=len(hits),
                  resident_executions=total, observed=sum(weights.values()),
                  reused=sum(weights[k] for k in hits))
    if learn:
        # Decay prior samples. Prefer repeated blocks, retaining bounded cold history.
        heat = {k: v // 2 for k, v in prior.items() if v > 1}
        for k, v in weights.items():
            heat[k] = min(0xffffffff, heat.get(k, 0) + v)
        heat = dict(sorted(heat.items(), key=lambda kv: (-kv[1], kv[0]))[:LIMIT])
        record = dict(schema=SCHEMA, identity=identity, heat=heat, check=digest(heat))
        path.parent.mkdir(mode=0o700, parents=True, exist_ok=True)
        descriptor, name = tempfile.mkstemp(dir=path.parent)
        temp = Path(name)
        try:
            with os.fdopen(descriptor, 'wb') as stream:
                stream.write(json.dumps(record).encode())
            os.replace(temp, path)
        finally:
            temp.unlink(missing_ok=True)
    return result


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('snapshot', type=Path)
    cli.add_argument('profile', type=Path, help='private directory for local profile files')
    for key in ('game-revision', 'engine-revision', 'hardware'):
        cli.add_argument('--' + key, required=True)
    cli.add_argument('--evaluate', action='store_true', help='do not learn from this snapshot')
    args = cli.parse_args()
    if args.snapshot.resolve() == args.profile.resolve():
        cli.error('profile must differ from snapshot')
    print(json.dumps(update(args.profile, json.loads(args.snapshot.read_bytes()),
                            args.game_revision, args.engine_revision, args.hardware,
                            not args.evaluate)))
