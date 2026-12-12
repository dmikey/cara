"""Clearly SYNTHETIC parser fixtures; not device or producer-work evidence."""
import hashlib
import json
import tempfile
from pathlib import Path
import sys
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import read_frame_work_counts as reader
from read_frame_work_counts import parse

FIELDS = [x[0] for x in json.loads((ROOT / 'docs/rg-slide-mali-handoff/evidence/'
          'counts-only-source-20261211/INTEGER-FIELD-INVENTORY.json').read_text())['fields']]
ENGINE = 'a' * 64  # Synthetic, never an actual engine fingerprint claim.
ENDS = (121, 241, 361, 481, 601, 721)


def synthetic():
    lines = ['1.000 11 22 I CaraReplay: load_ok slot=1 frame=0 engine=' + ENGINE]
    parts = (len(FIELDS) + 3) // 4
    for end in ENDS:
        for part in range(parts):
            names = FIELDS[part * 4:(part + 1) * 4]
            body = ','.join(name + ':' + str(FIELDS.index(name) + end) for name in names)
            lines.append('1.000 11 22 I CaraPerf: work_counts schema=1 pid=11 tid=22 end=' +
                         str(end) + ' clock_scope=phase clocked=false timings_measured=false '
                         'timings_present=false part=' + str(part) + ' parts=' + str(parts) +
                         ' fields=' + str(len(FIELDS)) + ' values=' + body + ' done=1')
    lines.append('1.000 11 22 I CaraReplay: stop frame=721 loaded=1')
    return '\n'.join(lines)


def read(text):
    return parse(text, pid=11, tid=22, engine=ENGINE, fields=FIELDS)


class CountsParser(unittest.TestCase):
    def test_synthetic_complete(self):
        data = read(synthetic())
        self.assertEqual(data['fields'], 205)
        self.assertEqual(data['parts_per_window'], 52)
        self.assertEqual(len(data['windows']), 6)
        self.assertFalse(data['timings_measured'])
        for end in ENDS:
            self.assertEqual(tuple(data['windows'][str(end)]), tuple(FIELDS))

    def test_synthetic_missing_duplicate_and_truncated(self):
        lines = synthetic().splitlines()
        for bad in ['\n'.join(lines[:2] + lines[3:]),
                    '\n'.join(lines[:2] + [lines[1]] + lines[2:]),
                    synthetic().replace(' done=1', '', 1),
                    synthetic().replace('fields=205', 'fields=204', 1),
                    synthetic().replace('parts=52', 'parts=51', 1),
                    synthetic().replace('part=0', 'part=52', 1)]:
            with self.subTest(bad=bad[:120]):
                with self.assertRaises(ValueError):
                    read(bad)

    def test_synthetic_wrong_identity_and_clock(self):
        source = synthetic()
        for old, new in [('pid=11', 'pid=12'), ('tid=22', 'tid=23'),
                         ('11 22 I CaraPerf', '11 23 I CaraPerf'),
                         ('schema=1', 'schema=2'), ('clock_scope=phase', 'clock_scope=gpu'),
                         ('clocked=false', 'clocked=true'),
                         ('timings_measured=false', 'timings_measured=true'),
                         ('timings_present=false', 'timings_present=true'),
                         ('end=121', 'end=122'), ('engine=' + ENGINE, 'engine=' + 'b' * 64),
                         ('stop frame=721 loaded=1', 'stop frame=721 loaded=0')]:
            with self.subTest(old=old):
                with self.assertRaises(ValueError):
                    read(source.replace(old, new, 1))

    def test_synthetic_types_and_fields(self):
        source = synthetic()
        first = FIELDS[0] + ':121'
        for value in ['-1', '+1', '01', '1.0', '1e3', 'NaN', '18446744073709551615',
                      '18446744073709551616', '9' * 200]:
            with self.subTest(value=value):
                with self.assertRaises(ValueError):
                    read(source.replace(first, FIELDS[0] + ':' + value, 1))
        for old, new in [(FIELDS[0] + ':121', 'unknown_counter:121'),
                         (FIELDS[1] + ':122', FIELDS[0] + ':122'),
                         (' schema=1 ', ' schema=1 unknown=1 '),
                         (' done=1', ' done=1 done=1')]:
            with self.subTest(old=old):
                with self.assertRaises(ValueError):
                    read(source.replace(old, new, 1))

    def test_synthetic_lifecycle_order(self):
        lines = synthetic().splitlines()
        swapped = list(lines);swapped[1], swapped[2] = swapped[2], swapped[1]
        reverse_windows = [lines[0]] + lines[53:105] + lines[1:53] + lines[105:]
        for bad in ['\n'.join([lines[1]] + [lines[0]] + lines[2:]),
                    '\n'.join(lines + [lines[1]]), '\n'.join(swapped),
                    '\n'.join(reverse_windows),
                    synthetic().replace('11 22 I CaraPerf', '11 22 E CaraPerf', 1),
                    synthetic().replace('11 22 I CaraPerf', '11 22 I WrongTag', 1),
                    synthetic().replace('11 22 I CaraReplay', '11 23 I CaraReplay', 1),
                    lines[0] + '\n1.000 11 22 E CaraReplay: run_error code=1\n' + '\n'.join(lines[1:]),
                    synthetic().replace('values=', 'values=' + 'X' * 800, 1)]:
            with self.subTest(bad=bad[:100]):
                with self.assertRaises(ValueError):
                    read(bad)

    def test_synthetic_cli_provenance_caps_and_exclusive_output(self):
        with tempfile.TemporaryDirectory(prefix='counts-reader-fixture-') as directory:
            root = Path(directory);log = root / 'synthetic.log';raw = synthetic().encode()
            log.write_bytes(raw)
            inv = root / 'inventory.json';inv.write_text(json.dumps({'fields': [[x, x] for x in FIELDS]}))
            ready = root / 'source-ready.json'
            ready.write_text(json.dumps({'metadata_files_sha256': {'INTEGER-FIELD-INVENTORY.json': hashlib.sha256(inv.read_bytes()).hexdigest()}}))
            output = root / 'result.json'
            args = ['reader', str(log), '--source-ready', str(ready), '--inventory', str(inv),
                    '--pid', '11', '--tid', '22', '--engine', ENGINE, '--output', str(output)]
            actual_parse = reader.parse
            def change_after_read(text, **kwargs):
                result = actual_parse(text, **kwargs)
                log.write_text('changed after parsed bytes were read')
                return result
            with patch.object(sys, 'argv', args), patch.object(reader, 'parse', change_after_read):
                reader.main()
            saved = output.read_bytes()
            self.assertEqual(json.loads(saved)['log_sha256'], hashlib.sha256(raw).hexdigest())
            log.write_bytes(raw)
            with patch.object(sys, 'argv', args):
                with self.assertRaises(FileExistsError):
                    reader.main()
            self.assertEqual(output.read_bytes(), saved)
            inv.write_text('{}')
            with patch.object(sys, 'argv', args):
                with self.assertRaises(ValueError):
                    reader.main()
            with log.open('wb') as stream:
                stream.truncate(reader.MAX_LOG_BYTES + 1)
            with patch.object(sys, 'argv', args):
                with self.assertRaises(ValueError):
                    reader.main()

    def test_synthetic_load_stop_and_foreign(self):
        lines = synthetic().splitlines()
        for bad in ['\n'.join(lines[1:]), '\n'.join(lines[:-1]),
                    '\n'.join([lines[0]] + lines), '\n'.join(lines + [lines[-1]])]:
            with self.assertRaises(ValueError):
                read(bad)
        foreign = lines[1].replace('11 22', '99 88').replace('pid=11', 'pid=99').replace('tid=22', 'tid=88')
        self.assertEqual(read(foreign + '\n' + synthetic())['ignored_foreign_records'], 1)
        with self.assertRaises(ValueError):
            read(lines[1].replace('11 22', '99 88') + '\n' + synthetic())


if __name__ == '__main__':
    unittest.main()
