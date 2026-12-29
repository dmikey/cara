"""Compare a packed GPU walk with its decoded-input GPU control, using private M4 reports."""
import json
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from import_m4_pair import LEDGER, lcd, require


def compare(packed, control):
    def read(directory, key):
        return json.loads((directory / (key + '.json')).read_text())

    a, b = (read(d, 'plan') for d in (packed, control))
    require(b.pop('CARA_GPU_PACKED_INPUTS', None) == '0', 'expected decoded control')
    require(a.pop('CARA_GPU_PACKED_INPUTS', '1') == '1', 'packed inputs disabled')
    require(a == b, 'input schedules or settings differ')
    mid, end = int(a['CARA_GLES_PARITY_START']), int(a['CARA_BENCHMARK_FRAMES'])
    require(0 < mid < end, 'need two distinct captures')
    pairs = []
    for folder in (packed, control):
        s = read(folder, 'benchmark-status')
        report = read(folder, 'frame-timing')
        require(s['cpu_vertex_draws'] == 0 and s['gpu_vertex_draws'] > 0 and
                s['gpu_backend'] == 'native_gles3' and s['result_code'] == 0 and
                s['frames'] == end and s['guest_cpu_percent'] == 100 and
                s['cpu_backend'] == 'fastinterp' and not s['adaptive_guest_cpu'],
                'unexpected renderer, guest settings or fallback')
        windows = report['windows']
        require(windows and windows[-1]['end_frame'] == end, 'incomplete trace')
        count = sum(w['gpu_packed_input_draws'] for w in windows)
        require(count > 0 if folder == packed else count == 0, 'unexpected packed draw count')
        pairs.append((s['title_id'], report['engine_build_fingerprint'], s['gpu_vertex_draws'],
                      [[w[k] for k in LEDGER] for w in windows]))
    require(pairs[0] == pairs[1], 'guest workloads differ')
    for index, final in [(mid, False), (end, True)]:
        x, y = (lcd(d, index, final) for d in (packed, control))
        for side in ('top', 'bottom'):
            require(x[side] == y[side] and x[side][1], f'{side} failed at {index}')
    print(f'{end} refreshes, {pairs[0][2]} GPU draws, both panels match at {mid} and {end}')


if __name__ == '__main__':
    compare(Path(sys.argv[1]), Path(sys.argv[2]))
