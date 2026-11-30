import sys,re,json
from pathlib import Path
sys.dont_write_bytecode=True
sys.path.insert(0,'/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-m1-jit-metal-current-20261125')
import replay_dual as d
r=Path(__file__).resolve().parent;s=Path('/Volumes/Fast/CaraBuild/cara-m1-jit-metal-current-20261125')
out=r/'ORDERED-BOUNDARY-ACTIVATION-READY.json';assert not out.exists()
review=d.read(r/'ORDERED-BOUNDARY-RUNTIME-REVIEW.json');assert review['passed']
for name,h in review['runtime_files'].items():assert d.sha(r/name)==h
d.base.quiet();rev,b,a=d.signin(s/'work/m1-jit-dual',s)
v=d.read(r/'NATIVE-SEGMENTS-LEDGER-SOURCE-READY.json');v['revision']=rev
v['runner_sha256']=d.sha(r/'run_ordered_boundary_activation.py')
v['harness_hashes']={p:d.sha(Path(p)) for p in v['harness_hashes']}
for name in ['run_ordered_boundary_activation.py','prepare_ordered_boundary_ready.py','ORDERED-BOUNDARY-RUNTIME-REVIEW.json','PRIVATE-PERFORMANCE-PRESET.json']:
 v['harness_hashes'][str(r/name)]=d.sha(r/name)
v['source_hashes']={p:d.sha(s/p) for p in v['source_hashes']}
manifest=d.read(r/'ordered-boundary-observer-source-2/PRODUCTION-SOURCE.json')
for p,row in manifest['files'].items():
 assert d.sha(s/p)==row['after'];v['source_hashes'][p]=row['after']
v['gate_hashes']={p:h for p,h in v['gate_hashes'].items() if not any(tag in p for tag in ['transfer-heap','native-segments-ledger'])}
for p,h in v['gate_hashes'].items():assert d.sha(r/p)==h and d.read(r/p)['passed']
for p in ['ordered-boundary-observer-component-2/RESULT.json','ordered-boundary-observer-build-1/RESULT.json','native-publish-ledger-matched-1/RESULT.json']:
 assert d.read(r/p)['passed'];v['gate_hashes'][p]=d.sha(r/p)
v['binaries']={k:{'path':str(p),'sha256':d.sha(p)} for k,p in b.items()}
v['metal_env']=d.read(r/'PRIVATE-PERFORMANCE-PRESET.json')['metal_env']
v['metal_references']={'frozen':d.read(r/'NATIVE-PUBLISH-LEDGER-SOURCE-READY.json')['references']['metal'], 'latest_same_work':{'folder':str(r/'native-segments-ledger-matched-1/metal-off-2'),'case_file':str(r/'native-segments-ledger-matched-1/metal-off-2/CASE.json'),'case_key':[]}}
v['gate_hashes']['ORDERED-BOUNDARY-RUNTIME-REVIEW.json']=d.sha(r/'ORDERED-BOUNDARY-RUNTIME-REVIEW.json')
v['observer_source_sha256']=d.sha(r/'ordered-boundary-observer-source-2/PRODUCTION-SOURCE.json')
v['parser']={'path':str(r/'ordered-boundary-observer-source-2/parse_ordered_boundary.py'),'sha256':d.sha(r/'ordered-boundary-observer-source-2/parse_ordered_boundary.py')}
v['reader_sha256']=d.sha(r/'read_ordered_boundary.py')
for name in ['read_ordered_boundary.py','build_ordered_boundary.py']:
 v['harness_hashes'][str(r/name)]=d.sha(r/name)
for ref in v['metal_references'].values():
 folder=Path(ref['folder']);guest=folder/'guest'
 paths=[Path(ref['case_file']),guest/'native-replay-ledger.csv']
 for frame in d.CAPTURES:
  capture=d.base.checkpoint(guest,frame)
  paths.extend(p for p in capture.rglob('*') if p.is_file())
 paths.extend(p for p in (guest/'sdmc').rglob('*') if p.is_file())
 for path in paths:v['harness_hashes'][str(path)]=d.sha(path)
v['scope']='ONE normalboot3000 current M1 metadata diagnostic: fixed VideoCore2704..2708 only. JIT100/all4/SDL1x/skip0/pacingQoS33/acceptedPublish+3importsON; rejectedoptionsOFF. Fullsame-renderer selectedbothLCD/state/work/filesparity and clean nativeownedexit BEFORE oneboundedpostexitPythonreader10s/1MiBlog. No per-eventclocks/newStatuspolls/GPUwork; metadata counts are not performance or merge authority. Stopfirstfailure/no retry/windowchase/bufferexpansion.'
d.write(out,v);print('READY',d.sha(out))
