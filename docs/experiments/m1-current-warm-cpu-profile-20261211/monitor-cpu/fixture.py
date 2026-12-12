from pathlib import Path
import sys,json,hashlib,ast
sys.dont_write_bytecode=True
root=Path(__file__).resolve().parent;profile=root.parent
sys.path.insert(0,str(profile));from recording import phase
prep=Path('/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-parallel-resume-20261207/build-prep');sys.path.insert(0,str(prep));import owned
assert hashlib.sha256((prep/'owned.py').read_bytes()).hexdigest()=='c86ee39d30b9747139963f43e883c16b6fc96d7a3ee44f5f06c7c7e283ca73bf'
owned.quiet();out=root/'attempt-1';out.mkdir(exist_ok=False)
class Proxy:
 def __init__(self):self.calls=0
 def session_sample(self,sid):return owned.session_sample(sid)
 def session_members(self,sid):
  self.calls+=1
  if self.calls==2:raise OSError('SYNTHETIC one cleanup inventory failure')
  return owned.session_members(sid)
child="import signal,time;signal.signal(signal.SIGTERM,signal.SIG_IGN);time.sleep(30)"
leader="import subprocess,sys,os,time;subprocess.Popen([sys.executable,'-c',"+repr(child)+"],preexec_fn=os.setpgrp);time.sleep(.2)"
cases=[('clean','pass',"print('ok')",owned),('nonzero','fail',"raise SystemExit(7)",owned),('log-bound','fail',"import sys,time;sys.stdout.write('x'*(2*2**20));sys.stdout.flush();time.sleep(30)",owned),('leader-reaped-subgroup','fail',leader,owned),('cleanup-inventory-failure','fail',leader,Proxy())]
results=[]
try:
 for name,expected,code,monitor in cases:
  raised=False
  try:phase(monitor,[sys.executable,'-c',code],out/name,4,guard=owned.quiet)
  except RuntimeError:raised=True
  receipt=json.loads((out/name/'PROCESS.json').read_text())
  assert receipt['passed']==(expected=='pass') and raised==(expected=='fail'),name
  assert receipt['reaped']and receipt['session_members_after_reap']==[],name
  assert owned.session_members(receipt['pid'])==[],name
  if name=='clean':assert receipt['exit']==0 and not receipt['cleanup']and not receipt['cleanup_errors']
  if name=='nonzero':assert receipt['exit']==7 and not receipt['cleanup']
  if name=='log-bound':assert 'exceeds1MiB'in receipt['failure'] and receipt['cleanup']
  if name=='leader-reaped-subgroup':assert {x['signal']for x in receipt['cleanup']}=={'SIGTERM','SIGKILL'}
  if name=='cleanup-inventory-failure':assert receipt['cleanup_errors'] and any(x['signal']=='SIGKILL'for x in receipt['cleanup'])
  results.append({'name':name,'passed':True,'receipt_sha256':hashlib.sha256((out/name/'PROCESS.json').read_bytes()).hexdigest()})
 finally_unused=None
finally:
 # Never rely on a passing fixture to retire a surviving synthetic session.
 for p in out.glob('*/LAUNCH.json'):
  sid=json.loads(p.read_text())['pid']
  members=owned.session_members(sid)
  if members:
   import os,signal,time
   for g in {m['pgid']for m in members}:
    if any(m['pgid']==g for m in owned.session_members(sid)):os.killpg(g,signal.SIGKILL)
   time.sleep(.2)
  assert not owned.session_members(sid)
assert len(results)==5
report={'passed':True,'cases':results,'recording_source_sha256':hashlib.sha256((profile/'recording.py').read_bytes()).hexdigest(),'fixture_source_sha256':hashlib.sha256(Path(__file__).read_bytes()).hexdigest(),'scope':'CPU-only SYNTHETIC Python lifecycle cases; no compiler/emulator/Metal/GPU/device/profile launched. Actual clean/nonzero/log1MiB/leader-reaped-owned-subgroup TERM-to-KILL and single inventory-failure cleanup all checked. No throughput or game proof.'}
(root/'GATE.json').write_text(json.dumps(report,indent=2)+'\n');print('PASS five CPU-only lifecycle cases')
