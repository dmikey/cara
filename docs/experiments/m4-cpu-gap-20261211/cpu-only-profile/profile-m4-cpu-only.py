from pathlib import Path
import json,subprocess,sys,time,os,signal,hashlib
R=Path('/Volumes/Fast/GPT/cara-m1-private-byte-output-20261209/artifacts/m4-cpu-only-trace-20261211');label=sys.argv[1];assert label in ('trace-on','trace-off','trace-gles');d=R/(label+'-attempt-1');assert not d.exists();env=dict(os.environ,DEVELOPER_DIR='/Volumes/Fast/Applications/Xcode.app/Contents/Developer');dev='00008132-000439E62E99001C';sys.path.insert(0,'/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-parallel-resume-20261207/build-prep');import owned as host
host.quiet();opts=R/'recording-options.json';settings={'Time Profiler':{'contextSwitchSampling':False,'highFrequencySampling':False,'recordKernelStacks':False,'recordWaitingThreads':False}}
if opts.exists():assert json.loads(opts.read_text())==settings
else:opts.write_text(json.dumps(settings,indent=2)+'\n')
ready=False
for i in range(3):
 p=R/(label+'-readiness2-lock-'+str(i)+'.json');subprocess.run(['/usr/bin/xcrun','devicectl','-q','-t','15','device','info','lockState','--device',dev,'--json-output',str(p)],env=env,check=True,timeout=25);assert not json.loads(p.read_text())['result']['passcodeRequired'];devices=subprocess.check_output(['/usr/bin/xcrun','xctrace','list','devices'],env=env,text=True,timeout=30);(R/(label+'-readiness2-devices-'+str(i)+'.txt')).write_text(devices);physical=devices.split('== Devices ==',1)[1].split('== Devices Offline ==',1)[0]
 if physical.count('iPad (')==1 and '('+dev+')' in physical:ready=True;break
 time.sleep(1)
assert ready,'Unique physical M4 not available; no native launched'
plan={'label':label,'scope':'One refresh-aligned actualcost profile, not quiettiming. Same3000normalboot FI100/FSoff/1x/sound/allGPU/captures2399+3000. Fine observersOFF; CPU-only samples: contextswitch/waiting/kernelstacks OFF. Refreshmarkers+CPUrows ON. All experimental optimizationsOFF except retained parser1/parallelMSL1/packing1/cache24/bytesonly1.','device':dev,'name':'iPad','record_seconds':60,'record_options':settings,'trace_bound_seconds':150,'runner_sha256':hashlib.sha256(Path('/private/tmp/replay-m4-cpu-only.py').read_bytes()).hexdigest(),'binary':json.loads((R/'SIGN-GATE.json').read_text())['signed_binary_sha256'],'previous_controls':'Previous fineclock profiles exposed observer cost. This new observer isolates production draw CPU; no candidate/runtime algorithm change.'};(R/(label+'-PROFILE-PLAN.json')).write_text(json.dumps(plan,indent=2)+'\n');h=t=None;receipt={'label':label,'passed':False,'cleanup_errors':[]};pid=None
try:
 with (R/(label+'-harness.log')).open('xb') as log:
  h=subprocess.Popen(['/usr/bin/python3','-B','/private/tmp/replay-m4-cpu-only.py',label],env=env,stdout=log,stderr=subprocess.STDOUT,start_new_session=True)
  until=time.monotonic()+60;launch=d/'launch.json'
  while time.monotonic()<until:
   assert h.poll() is None,'Harness stopped before launch'
   if launch.exists():
    try:info=json.loads(launch.read_text())['result']['process'];pid=info['processIdentifier'];assert info['executable'].endswith('/Cara-M4-Transfer-Test.app/cara-ios');break
    except json.JSONDecodeError:pass
   time.sleep(.2)
  assert pid;receipt['pid']=pid
  cmd=['/usr/bin/xcrun','xctrace','record','--template','Time Profiler','--device','iPad','--attach',str(pid),'--time-limit','60s','--recording-options',str(opts),'--output',str(R/(label+'.trace')),'--no-prompt'];receipt['command']=cmd
  with (R/(label+'-trace.log')).open('xb') as log2:
   t=subprocess.Popen(cmd,env=env,stdout=log2,stderr=subprocess.STDOUT,start_new_session=True);deadline=time.monotonic()+150
   while t.poll() is None:
    assert time.monotonic()<deadline,'Ownedtrace bound exceeded';host.quiet();time.sleep(.5)
   receipt['trace_exit']=t.wait();(d/'trace-finished').write_text(str(receipt['trace_exit'])+'\n')
  receipt['harness_exit']=h.wait(timeout=300);receipt['case_result']=json.loads((d/'RESULT.json').read_text());receipt['passed']=receipt['trace_exit']==0 and receipt['harness_exit']==0 and receipt['case_result']['passed']
except BaseException as e:receipt['failure']=repr(e);raise
finally:
 # Independent cleanup: one failed tool must not prevent cleaning the other.
 for child,name in ((t,'trace'),(h,'harness')):
  if child and child.poll() is None:
   if name=='harness' and pid:
    try:subprocess.run(['/usr/bin/xcrun','devicectl','-q','-t','15','device','process','terminate','--device',dev,'--pid',str(pid)],env=env,timeout=25,check=False)
    except BaseException as e:receipt['cleanup_errors'].append(repr(e))
   try:
    os.killpg(child.pid,signal.SIGTERM)
    try:child.wait(timeout=5)
    except subprocess.TimeoutExpired:os.killpg(child.pid,signal.SIGKILL);child.wait(timeout=5)
   except BaseException as e:receipt['cleanup_errors'].append(name+':'+repr(e))
 if receipt['cleanup_errors']:receipt['passed']=False
 (R/(label+'-PROFILE-RECEIPT.json')).write_text(json.dumps(receipt,indent=2)+'\n')
print(json.dumps({k:v for k,v in receipt.items() if k!='case_result'},indent=2));assert receipt['passed']
