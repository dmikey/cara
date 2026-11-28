import sys,json,signal
from pathlib import Path
sys.dont_write_bytecode=True
sys.path.insert(0,'/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-m1-jit-metal-current-20261125')
import build_color as c
g=c.g;original=g.owned_pids
def owned(rows,leader):
 r=original(rows,leader)
 if leader is not None:r.update(pid for pid,(_,group,_) in rows.items() if group==leader)
 return r
g.owned_pids=owned
root=Path(__file__).resolve().parent;overlay=root/'ownership-cost-source-1';out=root/'ownership-cost-component-1';out.mkdir();r={'passed':False,'scope':'Actual staged Authority.cpp/new writer interface against independent byte/materialization model; new candidate-specific CPU gate only, no renderer/GL/nativeplay','source_gate':json.loads((overlay/'SOURCE.json').read_text())}
for sig in (signal.SIGTERM,signal.SIGHUP):signal.signal(sig,g.signal_stop)
try:
 g.guard.quiet()
 g.phase('compile',['/usr/bin/clang++','-std=c++20','-O2','-I',overlay/'emulator/src','-I',g.source/'emulator/src','-I',g.source/'emulator/externals/boost',root/'ownership_cost_component.cpp',overlay/'emulator/src/video_core/renderer_metal/pica_metal_guest_authority.cpp','-o',out/'component'],60,out)
 for coverage,bounds in [(0,0),(1,0),(0,1),(1,1)]:
  name=f'case-{coverage}-{bounds}';g.phase(name,[out/'component',str(coverage),str(bounds)],30,out);assert (out/(name+'.log')).read_text().startswith('PASS ')
 r['passed']=True
except BaseException as e:r['error']=repr(e);raise
finally:g.write(out/'RESULT.json',r)
