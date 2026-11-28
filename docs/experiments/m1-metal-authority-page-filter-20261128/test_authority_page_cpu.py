import sys,json,signal,re
from pathlib import Path
sys.dont_write_bytecode=True
sys.path[:0]=[str(Path(__file__).resolve().parent),'/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-m1-jit-metal-current-20261125']
import replay_dual as d
import run_native_compare_20261127 as reader
import host_load_observer as host
root=Path(__file__).resolve().parent;source=Path('/Volumes/Fast/CaraBuild/cara-m1-jit-metal-current-20261125');ready=d.read(root/'AUTHORITY-PAGE-CPU-SOURCE-READY.json')
d.base.ROM=Path(ready['rom']['path']);d.base.quiet();revision,files,audits=d.signin(source/'work/m1-jit-dual',source)
assert ready['revision']==revision and ready['runner_sha256']==d.sha(Path(__file__))
for p,h in ready['source_hashes'].items():assert d.sha(source/p)==h
for p,h in ready['harness_hashes'].items():assert d.sha(Path(p))==h
for p,h in ready['gate_hashes'].items():assert d.sha(root/p)==h and d.read(root/p)['passed']
assert list(d.base.rom_identity())==ready['rom']['identity'] and d.sha(d.base.ROM)==ready['rom']['sha256']
for k,v in files.items():assert d.sha(v)==ready['binaries'][k]['sha256']
header=(source/'emulator/src/common/cpu_category_tracker.h').read_text();reader.CATS=tuple(re.findall(r'"([a-z0-9_]+)"',header.split(' Names = {',1)[1].split('};',1)[0]));assert len(reader.CATS)==40
out=root/'authority-page-cpu-1';out.mkdir();original=d.host_flags;coverage=True;bounds=False;page_filter=False

def flags(*a,**kw):
 env=original(*a,**kw);env.update(d.read(root/'PRIVATE-PERFORMANCE-PRESET.json')['metal_env'])
 env.update(CARA_METAL_REUSE_PUBLICATION_COVERAGE=str(int(coverage)),CARA_METAL_REPLACE_BOUND_REUSE=str(int(bounds)),CARA_METAL_AUTHORITY_PAGE_FILTER=str(int(page_filter)),CARA_NATIVE_PACING_OBSERVATION='0',CARA_NATIVE_METAL_INHERIT_UI_QOS='0')
 for k in ['INDEX_SNAPSHOT_PROOF','VERIFY_INDEX_SNAPSHOT_PROOF','REUSE_RAW_RESOLVE_PROOF','REUSE_SAMPLER_BINDINGS','VERTEX_CACHE_ORDERED_EVICTION','REUSE_REJECTED_VERTEX_PROBES','REUSE_SCAN_STATUS','CACHE_COMPLETED_WRITERS']:env['CARA_METAL_'+k]='0'
 return env
d.host_flags=flags
for s in (signal.SIGTERM,signal.SIGHUP):signal.signal(s,d.warm.interrupted)
report={'passed':False,'revision':revision,'scope':ready['scope'],'cases':{},'source_ready_sha256':d.sha(root/'AUTHORITY-PAGE-CPU-SOURCE-READY.json'),'host_before':host.snapshot()};data={}
try:
 for name,page_filter in [('off-first',False),('on',True),('off-final',False)]:
  d.base.quiet();d.signin(source/'work/m1-jit-dual',source)
  assert list(d.base.rom_identity())==ready['rom']['identity']
  guest,log,case=d.run_case(out/name,files['metal'],'metal',source,native_capture=True,cpu_breakdown=True);report['cases'][name]=case
  try:
   data[name]=d.summarize(guest,log,case,out/name);case['cpu_categories']=reader.categories(guest,case['stats']);case['candidate_flags']={'coverage':coverage,'bounds':bounds,'page_filter':page_filter}
   assert ('CARA_METAL_AUTHORITY_EMPTY_PAGE_PROOF active=1' in log)==page_filter
   assert 'HOST_LATENCY_ACTIVITY enabled=1' in log and 'HOST_LATENCY_ACTIVITY ended=1' in log and 'HOST_QOS_INHERIT enabled=0' in log
   prev=root/'latency-renderer-matched-1/metal-first';old=d.read(prev/'CASE.json');og=prev/'guest';raw=(d.read_ledger(og,'metal'),{f:d.pixels(d.rgb_metal(og,f)[0]) for f in d.CAPTURES});case['comparison']=d.compare(raw,data[name],old,case);assert case['comparison']['exact_both_lcds_and_work']
   if name!='off-first':case['pair_comparison']=d.compare(data['off-first'],data[name],report['cases']['off-first'],case);assert case['pair_comparison']['exact_both_lcds_and_work']
  except BaseException as e:case.update(passed=False,error=repr(e));raise
  finally:d.write(out/name/'CASE.json',case);d.write(out/'RESULT.json',report)
  cs=case['cpu_categories']['exclusive_cpu_ms_per_refresh'];print(name,json.dumps({'stats':case['stats'],'validation':cs['metal_publication_validate'],'map':cs['metal_publication_update'],'vertex_capture':cs['metal_bind_vertex_capture'],'mip_decode':cs['metal_bind_mip_decode'],'resolve':cs['metal_resolve_bytes'],'cpu_sum':case['cpu_categories']['exclusive_sum_ms']}),flush=True)
 report.update(passed=True,host_after=host.snapshot())
except BaseException as e:report['error']=repr(e);raise
finally:d.write(out/'RESULT.json',report)
