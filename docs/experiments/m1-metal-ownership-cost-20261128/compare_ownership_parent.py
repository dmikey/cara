import sys,json,signal,subprocess,hashlib
from pathlib import Path
sys.dont_write_bytecode=True
sys.path[:0]=[str(Path(__file__).resolve().parent),'/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-m1-jit-metal-current-20261125']
import replay_dual as d
import host_load_observer as host
root=Path(__file__).resolve().parent;source=Path('/Volumes/Fast/CaraBuild/cara-m1-jit-metal-current-20261125');ready=d.read(root/'OWNERSHIP-PARENT-SOURCE-READY.json');archive=Path(ready['parent_archive'])
d.base.ROM=Path(ready['rom']['path']);d.base.quiet();revision,new,audits=d.signin(source/'work/m1-jit-dual',source);assert revision==ready['revision'] and d.sha(Path(__file__))==ready['runner_sha256']
for p,h in ready['harness_hashes'].items():assert d.sha(Path(p))==h
for p,h in ready['source_hashes'].items():assert d.sha(source/p)==h
for p,h in ready['parent_source_hashes'].items():assert hashlib.sha256(subprocess.check_output(['git','-C',str(source),'show',ready['parent_revision']+':'+p])).hexdigest()==h
oldmeta=d.read(archive/'native-metal-audit.json');assert oldmeta['source_revision']==ready['parent_revision'] and not oldmeta['tracked_source_modified'] and oldmeta['cpu_jit_enabled'] and not oldmeta['shader_jit_enabled']
old=archive/'bin/cara-metal-rom.app/Contents/MacOS/cara-metal-rom';assert d.sha(old)==ready['parent_binary_sha256']==oldmeta['binary_sha256'] and d.sha(new['metal'])==ready['new_binary_sha256']
for name,h in oldmeta['runtime_metal_libraries'].items():assert d.sha(old.parent.parent/'Resources'/name)==h==audits['metal']['runtime_metal_libraries'][name]
assert d.sha(d.base.ROM)==ready['rom']['sha256'] and list(d.base.rom_identity())==ready['rom']['identity']
out=root/'ownership-parent-compare-1';out.mkdir();original=d.host_flags

def flags(*a,**kw):
 env=original(*a,**kw);env.update(d.read(root/'PRIVATE-PERFORMANCE-PRESET.json')['metal_env']);env.update(CARA_METAL_REUSE_PUBLICATION_COVERAGE='0',CARA_METAL_REPLACE_BOUND_REUSE='0',CARA_NATIVE_PACING_OBSERVATION='0',CARA_NATIVE_METAL_INHERIT_UI_QOS='0')
 for k in ['INDEX_SNAPSHOT_PROOF','VERIFY_INDEX_SNAPSHOT_PROOF','REUSE_RAW_RESOLVE_PROOF','REUSE_SAMPLER_BINDINGS','VERTEX_CACHE_ORDERED_EVICTION','REUSE_REJECTED_VERTEX_PROBES','REUSE_SCAN_STATUS','CACHE_COMPLETED_WRITERS']:env['CARA_METAL_'+k]='0'
 return env
d.host_flags=flags
for sig in (signal.SIGTERM,signal.SIGHUP):signal.signal(sig,d.warm.interrupted)
report={'passed':False,'revision':revision,'parent_revision':ready['parent_revision'],'cases':{},'scope':ready['scope'],'source_ready_sha256':d.sha(root/'OWNERSHIP-PARENT-SOURCE-READY.json'),'host_before':host.snapshot()};data={}
try:
 for name,binary in [('parent-first',old),('new-off',new['metal']),('parent-final',old)]:
  d.base.quiet();d.signin(source/'work/m1-jit-dual',source);assert d.sha(old)==ready['parent_binary_sha256']
  guest,log,case=d.run_case(out/name,binary,'metal',source,native_capture=True);report['cases'][name]=case
  try:
   data[name]=d.summarize(guest,log,case,out/name)
   assert 'HOST_LATENCY_ACTIVITY enabled=1' in log and 'HOST_LATENCY_ACTIVITY ended=1' in log and 'HOST_QOS_INHERIT enabled=0' in log
   ref=root/'latency-renderer-matched-1/metal-first';c=d.read(ref/'CASE.json');g=ref/'guest';raw=(d.read_ledger(g,'metal'),{f:d.pixels(d.rgb_metal(g,f)[0]) for f in d.CAPTURES});case['comparison']=d.compare(raw,data[name],c,case);assert case['comparison']['exact_both_lcds_and_work']
   if name!='parent-first':case['pair_comparison']=d.compare(data['parent-first'],data[name],report['cases']['parent-first'],case);assert case['pair_comparison']['exact_both_lcds_and_work']
  except BaseException as e:case.update(passed=False,error=repr(e));raise
  finally:d.write(out/name/'CASE.json',case);d.write(out/'RESULT.json',report)
  print(name,json.dumps(case['stats']),flush=True)
 report.update(passed=True,host_after=host.snapshot())
except BaseException as e:report['error']=repr(e);raise
finally:d.write(out/'RESULT.json',report)
