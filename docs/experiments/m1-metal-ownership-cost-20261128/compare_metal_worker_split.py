import sys,json,signal
from pathlib import Path
sys.dont_write_bytecode=True
sys.path[:0]=[str(Path(__file__).resolve().parent),'/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-m1-jit-metal-current-20261125']
import replay_dual as d
root=Path(__file__).resolve().parent;src=Path('/Volumes/Fast/CaraBuild/cara-m1-jit-metal-current-20261125');ready=d.read(root/'METAL-WORKER-SPLIT-SOURCE-READY.json');d.base.ROM=Path(ready['rom']['path']);d.base.quiet();rev,files,audits=d.signin(src/'work/m1-jit-dual',src);assert rev==ready['revision'] and d.sha(Path(__file__))==ready['runner_sha256']
for p,h in ready['source_hashes'].items():assert d.sha(src/p)==h
for p,h in ready['harness_hashes'].items():assert d.sha(Path(p))==h
assert d.sha(files['metal'])==ready['binary_sha256'] and d.read(root/'gl-worker-boundary-1/RESULT.json')['passed'] and list(d.base.rom_identity())==ready['rom']['identity'] and d.sha(d.base.ROM)==ready['rom']['sha256']
out=root/'metal-worker-split-1';out.mkdir();original=d.host_flags

def flags(*a,**kw):
 env=original(*a,**kw);env.update(d.read(root/'PRIVATE-PERFORMANCE-PRESET.json')['metal_env']);env.update(CARA_METAL_REUSE_PUBLICATION_COVERAGE='1',CARA_METAL_REPLACE_BOUND_REUSE='0',CARA_METAL_AUTHORITY_PAGE_FILTER='0',CARA_NATIVE_PACING_OBSERVATION='0',CARA_NATIVE_METAL_INHERIT_UI_QOS='0')
 for k in ['INDEX_SNAPSHOT_PROOF','VERIFY_INDEX_SNAPSHOT_PROOF','REUSE_RAW_RESOLVE_PROOF','REUSE_SAMPLER_BINDINGS','VERTEX_CACHE_ORDERED_EVICTION','REUSE_REJECTED_VERTEX_PROBES','REUSE_SCAN_STATUS','CACHE_COMPLETED_WRITERS']:env['CARA_METAL_'+k]='0'
 return env
d.host_flags=flags
for sig in (signal.SIGTERM,signal.SIGHUP):signal.signal(sig,d.warm.interrupted)
r={'passed':False,'revision':rev,'scope':ready['scope']}
try:
 guest,log,c=d.run_case(out/'metal',files['metal'],'metal',src,native_capture=True);r['case']=c;data=d.summarize(guest,log,c,out/'metal');assert 'HOST_LATENCY_ACTIVITY enabled=1' in log and 'HOST_LATENCY_ACTIVITY ended=1' in log
 prev=root/'latency-renderer-matched-1/metal-first';old=d.read(prev/'CASE.json');og=prev/'guest';raw=(d.read_ledger(og,'metal'),{f:d.pixels(d.rgb_metal(og,f)[0]) for f in d.CAPTURES});r['retained_comparison']=d.compare(raw,data,old,c);assert r['retained_comparison']['exact_both_lcds_and_work']
 gf=root/'gl-worker-boundary-1/gl';gc=d.read(gf/'CASE.json');gg=gf/'guest';gdata=(d.read_ledger(gg,'gl'),{f:d.pixels(d.rgb_gl(gg,f)[0]) for f in d.CAPTURES});r['gl_comparison']=d.compare(gdata,data,gc,c);assert not r['gl_comparison']['state_mismatch_refreshes'] and not r['gl_comparison']['work_count_mismatches'] and r['gl_comparison']['guest_sdmc_match']
 r['common_ledger_cpu600']={}
 for name,rows in [('metal',data[0]),('gl',gdata[0])]:
  a,b=rows[2400],rows[3000];r['common_ledger_cpu600'][name]={'owner_ms':(b['owner_cpu_ns']-a['owner_cpu_ns'])/600e6,'process_ms':(b['process_cpu_ns']-a['process_cpu_ns'])/600e6,'work':{k:b[k]-a[k] for k in d.WORK}}
 assert r['common_ledger_cpu600']['metal']['work']==r['common_ledger_cpu600']['gl']['work']
 r['gl_actual_worker_cpu600']=d.read(root/'gl-worker-boundary-1/RESULT.json')['cpu_ms_per_ref'];r['passed']=True;print(json.dumps({'passed':True,'stats400':c['stats'],'cpu600':r['common_ledger_cpu600'],'glworker600':r['gl_actual_worker_cpu600']}),flush=True)
except BaseException as e:r['error']=repr(e);raise
finally:
 if 'case' in r:d.write(out/'metal/CASE.json',r['case'])
 d.write(out/'RESULT.json',r)
