"""Retained XML only. No native execution, GPU access or production imports."""
import collections
import hashlib
import json
from pathlib import Path
import xml.etree.ElementTree as E

BASE = Path('/Volumes/Fast/CaraBuild/cara-m1-metal-results-20261127.noindex/kernel-cpu-profile-20261130-1/metal')
OUT = Path(__file__).resolve().parent / 'ALLOCATION-CALLERS.json'
PRIOR = Path(__file__).resolve().parent.parent / 'cara-m1-kernel-attribution-20261130' / 'ATTRIBUTION.json'
assert not OUT.exists()
def sha(p): return hashlib.sha256(p.read_bytes()).hexdigest()
assert sha(BASE / 'FINAL-TRACE-GATE.json') == '4aba65feb8cf6c16e7503e3113a67670a2be1200d521418f16cf52f41d64414e'
assert sha(PRIOR) == 'c9ec156eab9f6481975fdd310b0864d749ef65daf0c951bef854f6e76f9e44c5'
prior = json.loads(PRIOR.read_text())
assert prior['passed']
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
counts = collections.Counter(); paths = {}; n = 0; k = 0; allocation_samples = 0; allocation_weight = 0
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
        # Match the exact nearest-native family used by the closed attribution.
        # Preserve outer callers literally, including missing frames; no guessed consumers.
        if not native or not native[0].startswith('Cara::PicaMetalNativeDrawLane::AllocateBytes('):
            continue
        allocation_samples += 1; allocation_weight += w
        outer = tuple(native[1:])
        key = (role, outer)
        entry = paths.setdefault(key, {'samples':0, 'sample_weight_ns':0})
        entry['samples'] += 1; entry['sample_weight_ns'] += w; counts[role] += 1
assert n == gate['roi_sample_count'] and k == gate['usable_native_kernel_samples']
assert prior['native_running_samples'] == n and prior['kernel_samples'] == k
prior_allocation = [row for row in prior['exclusive_nearest_native_frame']
                    if row['nearest_native_symbol'].startswith('Cara::PicaMetalNativeDrawLane::AllocateBytes(')]
assert allocation_samples == sum(row['samples'] for row in prior_allocation)
assert allocation_weight == sum(row['sample_weight_ns'] for row in prior_allocation)
rows = []
for (role, outer), data in sorted(paths.items(), key=lambda item:-item[1]['sample_weight_ns']):
    rows.append({'role':role,
                 'immediate_outer_native_symbol':outer[0] if outer else '<no resolved outer Cara frame>',
                 'next_outer_native_symbol':outer[1] if len(outer)>1 else '<no second resolved outer Cara frame>',
                 'complete_resolved_outer_native_chain':list(outer), **data})
assert sum(row['samples'] for row in rows) == allocation_samples
assert sum(row['sample_weight_ns'] for row in rows) == allocation_weight
report = {'passed':True, 'source_sha256':sha(Path(__file__)),
          'final_gate_sha256':sha(BASE/'FINAL-TRACE-GATE.json'),
          'prior_attribution_sha256':sha(PRIOR), 'samples_sha256':gate['samples_sha256'],
          'native_pid':gate['native_pid'], 'owner_thread_id':gate['owner_thread_id'],
          'marker_times_ns':gate['marker_times_ns'],
          'native_running_samples':n, 'kernel_samples':k,
          'allocation_samples':allocation_samples, 'allocation_sample_weight_ns':allocation_weight,
          'roles':dict(counts), 'exclusive_outer_native_chains':rows,
          'scope':'Distinct retained exact-ROI allocation caller analysis only. Outer chain is nearest-leaf frame order after AllocateBytes, using only exact native binary path/name and resolved symbols. Missing or inlined frames remain unknown; these are observed caller stacks, not allocation counts, total CPU duration, stable lifetime proof, exact invocation coverage or predicted performance. No native/profiler/build/device access or project imports.'}
OUT.write_text(json.dumps(report,indent=2)+'\n')
print('PASS retained allocation callers:', n, 'running;', k, 'kernel;', allocation_samples, 'allocation;', len(rows), 'chains')
