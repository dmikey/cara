import sys,json,signal,hashlib
from pathlib import Path
sys.dont_write_bytecode=True
sys.path.insert(0,'/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-m1-jit-metal-current-20261125')
import build_color as color
g=color.g;stage=color.stage;original=g.owned_pids
def owned(rows,leader):
 result=original(rows,leader)
 if leader is not None:result.update(pid for pid,(_,group,_) in rows.items() if group==leader)
 return result
g.owned_pids=owned
r=Path('/Volumes/Fast/CaraBuild/cara-m1-metal-results-20261127.noindex');overlay=r/'ordered-boundary-observer-source-2'
digest=lambda p:hashlib.sha256(p.read_bytes()).hexdigest()
peer=json.loads((r/'ORDERED-BOUNDARY-RUNTIME-REVIEW.json').read_text());assert peer['passed']
for name,h in peer['runtime_files'].items():assert digest(r/name)==h
proof=json.loads((overlay/'PRODUCTION-SOURCE.json').read_text());gate=json.loads((r/'ordered-boundary-observer-component-2/RESULT.json').read_text())
assert gate['passed'] and gate['source_files']==proof['files']
assert gate['production_review_sha256']==digest(overlay/'PRODUCTION-REVIEW.json')
assert gate['independent_review_sha256']==digest(overlay/'INDEPENDENT-SOURCE-REVIEW.json')
g.guard.quiet();color.clean();parent=g.git('rev-parse','HEAD');assert parent==proof['parent']
for p,row in proof['files'].items():
 assert digest(overlay/'production-overlay'/p)==row['after']
 if row['before'] is None:assert not (g.source/p).exists()
 else:assert digest(g.source/p)==row['before']
out=r/'ordered-boundary-observer-build-1';out.mkdir();report={'passed':False,'parent':parent,'source_files':proof['files'],'cpu_gate_sha256':digest(r/'ordered-boundary-observer-component-2/RESULT.json'),'scope':'One private M1 build of defaultOFF metadata-only ordered boundary observer. All GPU work/checks/guest timing intact; GPU libraries byte identical. No native/app/public changes.'}
for sig in [signal.SIGTERM,signal.SIGHUP]:signal.signal(sig,g.signal_stop)
try:
 resources=g.build/'bin/cara-metal-rom.app/Contents/Resources'
 gpu_before={p.name:digest(p) for p in resources.glob('*.metallib')};assert len(gpu_before)==2
 report['prior_archive']=color.archive('pre-ordered-boundary-observer-8ff-closed')
 stage.localgit('apply','--check',str(overlay/'production-candidate.patch'));stage.localgit('apply',str(overlay/'production-candidate.patch'))
 for p,row in proof['files'].items():assert digest(g.source/p)==row['after']
 stage.localgit('add',*proof['files']);stage.localgit('commit','-m','Observe ordered Metal submission dependencies in one fixed diagnostic slice')
 color.clean();revision=g.git('rev-parse','HEAD');report['revision']=revision
 g.phase('metal',[sys.executable,g.source/'tools/build_native_metal.py','mac','--build-dir',g.build,'--shader-sources',g.compilers,'--prefix-path','/opt/homebrew','--jobs','2','--cpu-jit'],600,out)
 g.phase('gl',[g.tools/'cmake','--build',g.build,'--target','cara','--parallel','2'],300,out)
 stage.audit_gl('ordered-boundary-observer',out);color.clean()
 for label,name in [('metal','native-metal-audit.json'),('gl','native-cpu-jit-audit.json')]:
  v=json.loads((g.build/name).read_text());assert v['source_revision']==revision;report[label]=v
 gpu_after={p.name:digest(p) for p in resources.glob('*.metallib')}
 assert gpu_before==gpu_after;report['gpu_libraries_byte_identical']=gpu_after
 report['passed']=True
except BaseException as e:report['error']=repr(e);raise
finally:stage.write(out/'RESULT.json',report)
