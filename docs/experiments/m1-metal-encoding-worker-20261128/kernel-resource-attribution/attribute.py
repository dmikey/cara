"""Retained XML only. No native execution, GPU access or production imports."""
import collections
import hashlib
import json
from pathlib import Path
import xml.etree.ElementTree as E

BASE = Path('/Volumes/Fast/CaraBuild/cara-m1-metal-results-20261127.noindex/kernel-cpu-profile-20261130-1/metal')
OUT = Path(__file__).resolve().parent / 'ATTRIBUTION.json'
assert not OUT.exists()
def sha(p): return hashlib.sha256(p.read_bytes()).hexdigest()
assert sha(BASE / 'FINAL-TRACE-GATE.json') == '4aba65feb8cf6c16e7503e3113a67670a2be1200d521418f16cf52f41d64414e'
gate = json.loads((BASE / 'FINAL-TRACE-GATE.json').read_text())
assert gate['passed'] and gate['native_selected_both_lcd_state_work_files_passed']
assert sha(BASE / 'export-1/samples.xml') == gate['samples_sha256']
assert sha(BASE / 'KERNEL-STACKS.json') == gate['kernel_stacks_sha256']
assert (BASE / 'export-1/samples.xml').stat().st_size <= 64 * 2**20
root = E.parse(BASE / 'export-1/samples.xml').getroot()
ids = {e.attrib['id']:e for e in root.iter() if 'id' in e.attrib}
def res(e):
    visited = set()
    while e is not None and 'ref' in e.attrib:
        key = e.attrib['ref']; assert key not in visited; visited.add(key); e = ids[key]
    return e
def resolved_symbol(sym):
    return bool(sym) and sym not in ('???','<redacted>','<unknown>','Unknown','unknown','<unresolved>') and not sym.startswith(('0x','<unresolved>'))
def val(e):
    e = res(e); return (e.text or '').strip() if e is not None else ''
counts = collections.Counter(); paths = {}; n = 0; k = 0
for node in root.findall('node'):
    schema = node.find('schema')
    if schema is None or schema.attrib.get('name') != 'time-profile': continue
    cols = [c.findtext('mnemonic') for c in schema]
    for row in node.findall('row'):
        cells = dict(zip(cols, row))
        if int(val(res(cells['process']).find('pid'))) != gate['native_pid']: continue
        if not int(gate['marker_times_ns']['2400']) <= int(val(cells['time'])) < int(gate['marker_times_ns']['2800']): continue
        assert val(cells['thread-state']) == 'Running'; n += 1
        frames = [res(f) for f in res(cells['stack']).findall('frame')]
        def kernel(f):
            b = res(f.find('binary'))
            if b is None: return False
            name = b.attrib.get('name', ''); path = b.attrib.get('path', ''); sym = f.attrib.get('name', '')
            return (name in ('kernel', 'mach_kernel') or name.startswith('kernel.release')) and path.startswith(('/System/Library/Kernels/', '/System/Library/KernelCollections/')) and resolved_symbol(sym)
        if not any(kernel(f) for f in frames): continue
        k += 1; tid = int(val(res(cells['thread']).find('tid'))); w = int(val(cells['weight'])); assert 0 < w <= 10**9
        role = 'owner' if tid == gate['owner_thread_id'] else 'nonowner'
        names = [f.attrib.get('name', '<unresolved>') for f in frames]
        # Exclusive nearest-leaf Cara frame, preserving its exact symbol rather than guessing a category.
        native = []
        for f in frames:
            b = res(f.find('binary'))
            if b is not None and b.attrib.get('name') == 'cara-metal-rom' and b.attrib.get('path') == '/Volumes/Fast/CaraBuild/cara-m1-jit-metal-current-20261125/work/m1-jit-dual/bin/cara-metal-rom.app/Contents/MacOS/cara-metal-rom' and resolved_symbol(f.attrib.get('name','')):
                native.append(f.attrib.get('name', '<unresolved>'))
        key = (role, native[0] if native else '<no resolved Cara frame>')
        entry = paths.setdefault(key, {'samples':0, 'sample_weight_ns':0, 'kernel_symbols':collections.Counter(), 'driver_symbols':collections.Counter()})
        entry['samples'] += 1; entry['sample_weight_ns'] += w; counts[role] += 1
        for name in {f.attrib.get('name') for f in frames if kernel(f)}: entry['kernel_symbols'][name] += w
        for f in frames:
            b = res(f.find('binary')); name = f.attrib.get('name','')
            if b is not None and any(s in b.attrib.get('name','') for s in ('AGXMetal','IOGPU','Metal')):
                entry['driver_symbols'][name] += w
assert n == gate['roi_sample_count'] and k == gate['usable_native_kernel_samples']
rows = []
for (role, symbol), data in sorted(paths.items(), key=lambda i:-i[1]['sample_weight_ns']):
    for name in ('kernel_symbols','driver_symbols'):
        data[name] = [{'symbol':s,'inclusive_weight_ns':w} for s,w in data[name].most_common(10)]
    rows.append({'role':role,'nearest_native_symbol':symbol,**data})
assert sum(r['samples'] for r in rows) == k
report = {'passed':True,'source_sha256':sha(Path(__file__)),'final_gate_sha256':sha(BASE/'FINAL-TRACE-GATE.json'),'samples_sha256':gate['samples_sha256'],'native_running_samples':n,'kernel_samples':k,'roles':dict(counts),'exclusive_nearest_native_frame':rows,'scope':'Retained exact ROI only. Exclusive sample attribution by nearest resolved native binary frame; inclusive driver/kernel symbols overlap. Sampling weights are not API durations, quiet gains, GPU utilization or a matched GL comparison. No native frame is retained explicitly rather than assigned to an allocation.'}
OUT.write_text(json.dumps(report,indent=2)+'\n')
print('PASS retained kernel attribution:', n, 'running;', k, 'kernel;', len(rows), 'paths')
