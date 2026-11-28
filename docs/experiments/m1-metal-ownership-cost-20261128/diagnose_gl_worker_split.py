import sys,json,signal,csv
from pathlib import Path
sys.dont_write_bytecode=True
sys.path[:0]=[str(Path(__file__).resolve().parent),'/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-m1-jit-metal-current-20261125']
import replay_dual as d
root=Path(__file__).resolve().parent;source=Path('/Volumes/Fast/CaraBuild/cara-m1-jit-metal-current-20261125');ready=d.read(root/'GL-WORKER-SPLIT-SOURCE-READY.json')
d.base.ROM=Path(ready['rom']['path']);d.base.quiet();revision,files,audits=d.signin(source/'work/m1-jit-dual',source);assert revision==ready['revision'] and d.sha(Path(__file__))==ready['runner_sha256']
for p,h in ready['source_hashes'].items():assert d.sha(source/p)==h
for p,h in ready['harness_hashes'].items():assert d.sha(Path(p))==h
assert d.sha(files['gl'])==ready['binary_sha256'] and list(d.base.rom_identity())==ready['rom']['identity'] and d.sha(d.base.ROM)==ready['rom']['sha256']
out=root/'gl-worker-split-1';out.mkdir();original=d.host_flags

def flags(*a,**kw):
 env=original(*a,**kw);env.update(CARA_NATIVE_PROFILE_SNAPSHOT='1',CARA_NATIVE_PROFILE_GPU_COMPLETE='0',CARA_RENDER_BOOKKEEPING_PROFILE='1');return env
d.host_flags=flags
for sig in (signal.SIGTERM,signal.SIGHUP):signal.signal(sig,d.warm.interrupted)
r={'passed':False,'revision':revision,'scope':ready['scope']}
try:
 guest,log,case=d.run_case(out/'gl',files['gl'],'gl',source,diagnostic=True,native_capture=True);r['case']=case;now=d.summarize(guest,log,case,out/'gl')
 prev=root/'ownership-renderer-matched-1/gl-first';old=d.read(prev/'CASE.json');og=prev/'guest';raw=(d.read_ledger(og,'gl'),{f:d.pixels(d.rgb_gl(og,f)[0]) for f in d.CAPTURES});r['comparison']=d.compare(raw,now,old,case);assert r['comparison']['exact_both_lcds_and_work']
 a=d.read(guest/'native-benchmark-before-profile.json');b=d.read(guest/'native-benchmark-after-profile.json');assert a['frame']==2400 and b['frame']==3000 and a['gl_command_queue_enabled'] and b['gl_command_queue_enabled'] and a['timing_counter_mode']==b['timing_counter_mode']=='enabled' and not a['gpu_complete_requested'] and not b['gpu_complete_requested']
 keys=['thread_cpu_ns','process_cpu_ns','worker_thread_cpu_ns','vertex_prepare_seconds','vertex_upload_seconds','vertex_reuse_check_seconds','vertex_upload_bytes','vertex_index_upload_bytes','vertex_upload_reused_bytes','vertex_upload_reused_textures','vertex_storage_allocations','vertex_index_cache_hits','vertex_index_cache_misses']
 r['profile_boundary_frames']=[2400,3000];r['deltas']={k:b[k]-a[k] for k in keys};assert all(x>=0 for x in r['deltas'].values())
 r['cpu_ms_per_ref']={k:r['deltas'][k]/600e6 for k in keys[:3]}
 r['passed']=True;print(json.dumps({'passed':True,'cpu600':r['cpu_ms_per_ref'],'deltas':r['deltas']}),flush=True)
except BaseException as e:r['error']=repr(e);raise
finally:
 if 'case' in r:d.write(out/'gl/CASE.json',r['case'])
 d.write(out/'RESULT.json',r)
