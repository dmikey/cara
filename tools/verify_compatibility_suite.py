#!/usr/bin/env python3
"""Verify a private set of physical gameplay replays for a release candidate.

The manifest points to local artifacts and is not intended for the repository.
Only scalar results are written to the optional output file.
"""

import argparse
import json
from pathlib import Path

if __package__:
    from .verify_game_replay import (ReplayFailure, compare_baseline, read_object,
                                     require, verify)
else:
    from verify_game_replay import (ReplayFailure, compare_baseline, read_object,
                                    require, verify)


def verify_suite(manifest):
    require(isinstance(manifest.get('required_scenes'), list) and
            manifest['required_scenes'] and
            all(isinstance(name, str) and name.strip()
                for name in manifest['required_scenes']),
            'SUITE', 'required_scenes must name at least one gameplay scene')
    require(len(set(manifest['required_scenes'])) == len(manifest['required_scenes']),
            'SUITE', 'required_scenes contains duplicates')
    runs = manifest.get('runs')
    require(isinstance(runs, list) and runs, 'SUITE', 'no physical replays listed')
    results = []
    seen = set()
    for entry in runs:
        require(isinstance(entry, dict), 'SUITE', 'replay entry is not an object')
        name = entry.get('scene')
        require(isinstance(name, str) and name.strip() and name not in seen,
                'SUITE', 'replay scene is missing or duplicated')
        seen.add(name)
        require(all(isinstance(entry.get(key), str) and entry[key]
                    for key in ('folder', 'expect', 'review')),
                'SUITE', f'{name}: missing replay artifact path')
        expectation = read_object(Path(entry['expect']))
        require(expectation.get('scene') == name, 'SUITE',
                f'{name}: replay expectation names another scene')
        try:
            result = verify(Path(entry['folder']), expectation,
                            read_object(Path(entry['review'])))
            if entry.get('baseline'):
                result = compare_baseline(result,
                                          read_object(Path(entry['baseline'])),
                                          entry.get('max_regression_percent', 10),
                                          entry.get('require_pixel_parity', False))
            results.append(dict(scene=name, verdict='PASS',
                                title_id=result['title_id'],
                                hardware=result['hardware'],
                                cache=result['cache'],
                                frames=result['frames'],
                                slowest_window_p99_ms=result['slowest_window_p99_ms'],
                                worst_ms=result['worst_ms']))
        except ReplayFailure as error:
            results.append(dict(scene=name, verdict='FAIL', category=error.category,
                                detail=str(error)))
    missing = sorted(set(manifest['required_scenes']) - seen)
    for name in missing:
        results.append(dict(scene=name, verdict='FAIL', category='MISSING',
                            detail='required gameplay replay was not supplied'))
    return dict(verdict='PASS' if all(row['verdict'] == 'PASS' for row in results)
                else 'FAIL', scenes=results)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('manifest', type=Path)
    parser.add_argument('--output', type=Path)
    args = parser.parse_args()
    try:
        result = verify_suite(read_object(args.manifest))
    except ReplayFailure as error:
        result = dict(verdict='FAIL', category=error.category, detail=str(error))
    encoded = json.dumps(result, sort_keys=True, indent=2) + '\n'
    if args.output:
        args.output.write_text(encoded)
    print(encoded, end='')
    return 0 if result['verdict'] == 'PASS' else 1


if __name__ == '__main__':
    raise SystemExit(main())
