#!/usr/bin/env python3
"""Strict post-exit counts-only reader. Does not launch or control an emulator."""
import argparse
import hashlib
import json
from pathlib import Path
import re

MAX_LOG_BYTES = 16 * 1024 * 1024
PER_PART = 4
UINT64_SENTINEL = (1 << 64) - 1
KEYS = ('schema', 'pid', 'tid', 'end', 'clock_scope', 'clocked',
        'timings_measured', 'timings_present', 'part', 'parts', 'fields', 'values', 'done')
PREFIX = re.compile(r'^\s*\d+(?:\.\d+)?\s+(\d+)\s+(\d+)\s+([VDIWEAF])\s+(\S+?)\s*:\s*(.*)$')


def require(condition, message):
    if not condition:
        raise ValueError(message)


def uint(text):
    require(bool(re.fullmatch(r'0|[1-9][0-9]{0,19}', text)), 'Noncanonical unsigned integer')
    value = int(text)
    require(value < UINT64_SENTINEL, 'Unsupported saturated/overflow value')
    return value


def parse(text, *, pid, tid, engine, fields, ends=(121, 241, 361, 481, 601, 721)):
    """Return complete owner-bound integer vectors, never timing estimates."""
    require(len(text.encode('utf-8')) <= MAX_LOG_BYTES, 'Log cap exceeded')
    require(type(pid) is int and type(tid) is int and pid > 0 and tid > 0, 'Invalid owner')
    require(bool(re.fullmatch('[0-9a-f]{64}', engine)), 'Invalid expected engine fingerprint')
    fields = tuple(fields)
    ends = tuple(ends)
    require(0 < len(fields) <= 512 and len(set(fields)) == len(fields), 'Invalid field schema')
    require(all(re.fullmatch(r'[A-Za-z_][A-Za-z0-9_.]*', x) for x in fields), 'Invalid field name')
    require(bool(ends) and tuple(sorted(set(ends))) == ends and 0 < ends[0] <= ends[-1] <= 12000,
            'Invalid expected window schedule')
    parts = (len(fields) + PER_PART - 1) // PER_PART
    windows = {end: {} for end in ends}
    loads = stops = ignored = 0
    state = "before_load"
    sequence = 0
    for line in text.splitlines():
        m = PREFIX.match(line)
        if not m:
            require('work_counts ' not in line, 'Malformed counts log prefix')
            continue
        prefix_pid, prefix_tid, level, tag, message = m.groups()
        prefix_pid, prefix_tid = int(prefix_pid), int(prefix_tid)
        if prefix_pid != pid:
            if tag == 'CaraPerf' and message.startswith('work_counts '):
                require(not re.search(r'\bpid=' + str(pid) + r'(?: |$)', message),
                        'Foreign prefix claims current owner')
                ignored += 1
            continue
        if tag == 'CaraReplay':
            require(not any(x in message for x in ('load_failed', 'run_error', 'guest_shutdown')),
                    'Native failure in owner log')
            if message.startswith('load_ok '):
                require(prefix_tid == tid and level == 'I' and message ==
                        'load_ok slot=1 frame=0 engine=' + engine, 'Wrong load identity')
                require(state == 'before_load', 'Reordered or duplicate load')
                loads += 1
                state = 'recording'
            if message.startswith('stop '):
                require(prefix_tid == tid and level == 'I' and message ==
                        'stop frame=' + str(ends[-1]) + ' loaded=1', 'Wrong stop identity')
                require(state == 'recording' and sequence == len(ends) * parts,
                        'Stop before complete work windows or duplicate stop')
                stops += 1
                state = 'stopped'
            continue
        if tag != 'CaraPerf' or not message.startswith('work_counts '):
            continue
        require(state == 'recording', 'Work before load or after stop')
        require(prefix_tid == tid and level == 'I', 'Wrong counts thread or level')
        require(len(message.encode('utf-8')) < 768, 'Counts message transport bound')
        tokens = message.split(' ')
        require(tokens[0] == 'work_counts' and len(tokens) == len(KEYS) + 1, 'Counts token count')
        pairs = [x.split('=', 1) for x in tokens[1:]]
        require(all(len(x) == 2 for x in pairs), 'Malformed metadata')
        require(tuple(x[0] for x in pairs) == KEYS, 'Unknown, duplicate or reordered metadata')
        row = dict(pairs)
        require(row['schema'] == '1' and row['done'] == '1', 'Schema or completion marker')
        require(row['clock_scope'] == 'phase' and row['clocked'] == 'false' and
                row['timings_measured'] == 'false' and row['timings_present'] == 'false',
                'Clocked or ambiguous timing record')
        require(uint(row['pid']) == pid and uint(row['tid']) == tid, 'Wrong row owner')
        end, part = uint(row['end']), uint(row['part'])
        require(end in windows and part < parts, 'Unknown window or part')
        require(sequence < len(ends) * parts and end == ends[sequence // parts] and
                part == sequence % parts, 'Reordered window or part')
        require(uint(row['parts']) == parts and uint(row['fields']) == len(fields), 'Schema size')
        require(part not in windows[end], 'Duplicate part')
        values = row['values'].split(',')
        wanted = fields[part * PER_PART:(part + 1) * PER_PART]
        require(len(values) == len(wanted), 'Part value count')
        decoded = {}
        for item, name in zip(values, wanted):
            pair = item.split(':', 1)
            require(len(pair) == 2 and pair[0] == name, 'Unknown, missing or reordered field')
            decoded[name] = uint(pair[1])
        windows[end][part] = decoded
        sequence += 1
    require(loads == 1 and stops == 1 and state == 'stopped', 'Missing checked lifecycle')
    result = {}
    for end, chunks in windows.items():
        require(set(chunks) == set(range(parts)), 'Missing counts part/window')
        flat = {}
        for part in range(parts):
            flat.update(chunks[part])
        require(tuple(flat) == fields, 'Incomplete field vector')
        result[str(end)] = flat
    return {'passed': True, 'schema': 1, 'pid': pid, 'tid': tid, 'engine': engine,
            'clock_scope': 'phase', 'clocked': False, 'timings_measured': False,
            'fields': len(fields), 'parts_per_window': parts, 'windows': result,
            'ignored_foreign_records': ignored,
            'scope': 'Integer-vector transport/identity only. Availability, positive real producer '
                     'work, strict parity, remap metadata, raw frame/ROI and LCD/file/native gates '
                     'remain separate. Disabled diagnostic zeros are unmeasured, not no waits.'}


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('log', type=Path)
    cli.add_argument('--source-ready', required=True, type=Path)
    cli.add_argument('--inventory', required=True, type=Path)
    cli.add_argument('--pid', required=True, type=int)
    cli.add_argument('--tid', required=True, type=int)
    cli.add_argument('--engine', required=True)
    cli.add_argument('--output', required=True, type=Path)
    args = cli.parse_args()
    require(args.log.stat().st_size <= MAX_LOG_BYTES, 'Log cap exceeded')
    ready_raw = args.source_ready.read_bytes()
    ready = json.loads(ready_raw)
    expected = ready['metadata_files_sha256']['INTEGER-FIELD-INVENTORY.json']
    inventory_raw = args.inventory.read_bytes()
    require(hashlib.sha256(inventory_raw).hexdigest() == expected,
            'Inventory/source-ready hash mismatch')
    inventory = json.loads(inventory_raw)
    with args.log.open('rb') as stream:
        log_raw = stream.read(MAX_LOG_BYTES + 1)
    require(len(log_raw) <= MAX_LOG_BYTES, 'Log grew beyond cap')
    result = parse(log_raw.decode('utf-8'), pid=args.pid, tid=args.tid, engine=args.engine,
                   fields=[x[0] for x in inventory['fields']])
    result['log_sha256'] = hashlib.sha256(log_raw).hexdigest()
    result['source_ready_sha256'] = hashlib.sha256(ready_raw).hexdigest()
    with args.output.open('x') as stream:
        stream.write(json.dumps(result, indent=2) + '\n')


if __name__ == '__main__':
    main()
