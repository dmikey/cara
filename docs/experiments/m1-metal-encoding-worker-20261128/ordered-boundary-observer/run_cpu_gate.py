# SOURCE ONLY, not run. Parent assigns host slot only after independent review.
import sys,json,hashlib,signal
from pathlib import Path
sys.dont_write_bytecode=True
sys.path.insert(0,'/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-m1-jit-metal-current-20261125')
import build_color as c
g=c.g;old=g.owned_pids
def owned(rows,leader):
 result=old(rows,leader)
 if leader is not None:result.update(pid for pid,(_,group,_) in rows.items() if group==leader)
 return result
g.owned_pids=owned
r=Path('/Volumes/Fast/CaraBuild/cara-m1-metal-results-20261127.noindex')
stage=r/'ordered-boundary-observer-source-2';out=r/'ordered-boundary-observer-component-2'
assert stage.exists() and not out.exists()
sha=lambda p:hashlib.sha256(p.read_bytes()).hexdigest()
proof=json.loads((stage/'PRODUCTION-REVIEW.json').read_text());peer=json.loads((stage/'INDEPENDENT-SOURCE-REVIEW.json').read_text())
assert peer['passed'] and peer['production_review_sha256']==sha(stage/'PRODUCTION-REVIEW.json')
for n,h in proof['artifacts_sha256'].items():assert sha(stage/n)==h
for n,row in proof['files'].items():
 assert sha(stage/'production-overlay'/n)==row['after']
 if row['before'] is None:assert not (g.source/n).exists()
 else:assert sha(g.source/n)==row['before']
out.mkdir();report={'passed':False,'scope':'NEW portable numeric recorder/lifecycle/negative cases + SYNTHETIC parser controls and actualnew runtimeheader syntax. No new engine/native/Metalcontext/GL/game/device work.','source_files':proof['files'],'production_review_sha256':sha(stage/'PRODUCTION-REVIEW.json'),'independent_review_sha256':sha(stage/'INDEPENDENT-SOURCE-REVIEW.json')}
for sig in [signal.SIGTERM,signal.SIGHUP]:signal.signal(sig,g.signal_stop)
try:
 g.guard.quiet();c.clean()
 overlay=stage/'production-overlay/emulator/src';includes=['-I',overlay,'-I',g.source/'emulator/src','-I',g.source/'emulator/externals/boost','-I',g.source/'emulator/externals/fmt/include']
 clang=['/usr/bin/clang++','-std=c++20','-O2','-UNDEBUG']
 g.phase('actual-header',clang+['-fobjc-arc','-fsyntax-only','-x','objective-c++']+includes+[stage/'positive_observer_header.mm'],45,out)
 g.phase('recorder-compile',clang+['-I',overlay/'video_core/renderer_metal',stage/'recorder_fixture.cpp','-o',out/'recorder'],45,out)
 g.phase('recorder',[out/'recorder'],15,out)
 assert 'PASS portable ordered-boundary recorder' in (out/'recorder.log').read_text()
 g.phase('synthetic-parser',[sys.executable,'-B',stage/'test_parser.py'],20,out)
 assert 'PASS SYNTHETIC ordered-boundary parser' in (out/'synthetic-parser.log').read_text()
 report['passed']=True
except BaseException as e:report['error']=repr(e);raise
finally:g.write(out/'RESULT.json',report)
