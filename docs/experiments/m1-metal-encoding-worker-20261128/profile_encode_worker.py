import sys,json,threading,time,signal,subprocess,os
from pathlib import Path
sys.dont_write_bytecode=True
sys.path.insert(0,'/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-m1-jit-metal-current-20261125')
import replay_dual as d
import host_gate_full as h
root=Path(__file__).resolve().parent;src=Path('/Volumes/Fast/CaraBuild/cara-m1-jit-metal-current-20261125');out=root/'encode-worker-stack-1'
d.base.ROM=Path(d.read(root/'local-rom-1/RECEIPT.json')['destination']);d.base.quiet();rev,binaries,audits=d.signin(src/'work/m1-jit-dual',src)
gate=d.read(root/'encode-worker-build-2/RESULT.json');assert gate['passed'] and gate['revision']==rev
ready=d.read(root/'ENCODE-WORKER-STACK-SOURCE-READY.json');assert ready['revision']==rev and ready['runner_sha256']==d.sha(Path(__file__))
for p,hsh in ready['source_hashes'].items():assert d.sha(src/p)==hsh
for p,hsh in ready['harness_hashes'].items():assert d.sha(Path(p))==hsh
assert d.sha(binaries['metal'])==ready['binary_sha256'] and d.read(root/'encode-worker-renderer-matched-1/RESULT.json')['passed']
out.mkdir();report={'passed':False,'revision':rev,'scope':'One distinct worker CPU stack after matched bracket; JIT CLK100/all4/sound/fullwork, same worker flags and ownership proof. Separate from timing runs; all selected bothLCD/state/work/files exact. Identify queue/cache worker overhead, not GPU utilization or performance proof.','host_before':h.snapshot()}
for sig in (signal.SIGTERM,signal.SIGHUP):signal.signal(sig,d.warm.interrupted)
original=d.host_flags
def flags(*a,**kw):
 env=original(*a,**kw);env.update(d.read(root/'PRIVATE-PERFORMANCE-PRESET.json')['metal_env'])
 env.update(CARA_METAL_REUSE_PUBLICATION_COVERAGE='1',CARA_METAL_REPLACE_BOUND_REUSE='0',CARA_NATIVE_PACING_OBSERVATION='0',CARA_NATIVE_METAL_INHERIT_UI_QOS='0')
 for k in ['INDEX_SNAPSHOT_PROOF','VERIFY_INDEX_SNAPSHOT_PROOF','REUSE_RAW_RESOLVE_PROOF','REUSE_SAMPLER_BINDINGS','VERTEX_CACHE_ORDERED_EVICTION','REUSE_SCAN_STATUS','CACHE_COMPLETED_WRITERS']:env['CARA_METAL_'+k]='0'
 env.update(CARA_METAL_ENCODER_WORKER='1',CARA_METAL_AUTHORITY_PAGE_FILTER='0',CARA_METAL_REUSE_REJECTED_VERTEX_PROBES='1')
 return env
d.host_flags=flags
real_popen=subprocess.Popen;owned={};done=threading.Event();stop=threading.Event();sample={}
def launch(args,*a,**kw):
 child=real_popen(args,*a,**kw)
 if str(args[0])==str(binaries['metal']):owned['pid']=child.pid
 return child
subprocess.Popen=launch

def collect():
 child=None;start=time.monotonic()
 try:
  marker=out/'metal/guest/frame-2400/metal-benchmark-frame.json'
  while not marker.exists():
   if done.wait(.1):raise RuntimeError('Native finished before sample window')
   if time.monotonic()-start>200:raise TimeoutError('No sampling checkpoint')
  pid=owned['pid'];d.base.quiet(pid)
  args=['/usr/bin/sample',str(pid),'2','1','-mayDie','-file',str(out/'current-metal-sample.txt')]
  with (out/'sample.log').open('xb') as log:
   child=real_popen(args,stdout=log,stderr=subprocess.STDOUT,start_new_session=True)
   sample.update(argv=args,pid=child.pid,native_pid=pid,trigger='after Metal capture2400',checks=0)
   until=time.monotonic()+45
   while child.poll() is None:
    sample['checks']+=1
    if stop.is_set():raise RuntimeError('Native failed; stop owned sampler')
    if time.monotonic()>until:raise TimeoutError('Sampler exceeded45s including symbolication')
    p=out/'current-metal-sample.txt'
    if p.exists() and p.stat().st_size>12*2**20:raise RuntimeError('Sample output exceeds12MiB')
    time.sleep(.1)
  sample['exit']=child.returncode;assert child.returncode==0 and (out/'current-metal-sample.txt').is_file();sample['passed']=True
 except BaseException as e:sample.update(passed=False,error=repr(e))
 finally:
  if child is not None:
   for sig in (signal.SIGTERM,signal.SIGKILL):
    if not d.base.group_alive(child.pid):break
    os.killpg(child.pid,sig)
    try:child.wait(timeout=3)
    except subprocess.TimeoutExpired:pass
   child.wait(timeout=4);sample['group_empty']=not d.base.group_alive(child.pid)
  d.write(out/'SAMPLE.json',sample)
thread=threading.Thread(target=collect);thread.start()
try:
 guest,log,c=d.run_case(out/'metal',binaries['metal'],'metal',src,native_capture=True);report['case']=c;d.summarize(guest,log,c,out/'metal')
 ref=root/'latency-renderer-matched-1/metal-first';old=d.read(ref/'CASE.json');og=ref/'guest';raw=(d.read_ledger(og,'metal'),{f:d.pixels(d.rgb_metal(og,f)[0]) for f in d.CAPTURES});now=(d.read_ledger(guest,'metal'),{f:d.pixels(d.rgb_metal(guest,f)[0]) for f in d.CAPTURES});report['comparison']=d.compare(raw,now,old,c);assert report['comparison']['exact_both_lcds_and_work']
 assert 'HOST_LATENCY_ACTIVITY enabled=1' in log and 'HOST_LATENCY_ACTIVITY ended=1' in log and 'HOST_QOS_INHERIT enabled=0' in log
 report['passed']=True
except BaseException as e:report['error']=repr(e);stop.set();raise
finally:
 done.set();thread.join(timeout=50);report.update(sampling=sample,host_after=h.snapshot());report['passed']=report['passed'] and sample.get('passed',False) and not thread.is_alive();d.write(out/'RESULT.json',report)
print(json.dumps({'passed':report['passed'],'sampling':sample}),flush=True)
