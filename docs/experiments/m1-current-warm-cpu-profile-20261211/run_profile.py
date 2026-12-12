"""One reviewed six-case performance bracket, only after correctness PASS. No retries."""
from pathlib import Path
import sys,os,json,hashlib,subprocess,re,traceback
sys.dont_write_bytecode=True
W=Path('/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3')
prior=W/'outputs/cara-parallel-resume-20261207';prep=prior/'build-prep';helpers=prior/'runtime-prep/helpers'
source=Path('/Volumes/Fast/GPT/cara-m1-private-byte-output-20261209/cara');build=source.parent/'build';root=source.parent/'artifacts/submit-wait-20261210';out=source.parent/'artifacts/m1-current-warm-cpu-profile-20261211/runtime-attempt-1'
sha=lambda p:hashlib.sha256(Path(p).read_bytes()).hexdigest()
assert not out.exists()
old=json.loads((root/'linear-comparison-attempt-1/REPORT.json').read_text())
assert not old['passed'] and all('process' not in c for c in old['cases'])
assert not list((root/'linear-comparison-attempt-1').glob('*/native/PROCESS.json'))
release=json.loads((out.parent/'RELEASE.json').read_text());assert release['released'] is True
assert release['source_ready_sha256']==sha(root/'LABEL-ENGINE-SOURCE-READY.json')
assert release['correctness_sha256']==sha(root/'linear-correctness-attempt-1/REPORT.json')
assert release['runner_sha256']==sha(__file__)
assert release['profile_source_ready_sha256']==sha(out.parent/'SOURCE-READY.json')
profile_source=json.loads((out.parent/'SOURCE-READY.json').read_text())
for n,h in profile_source['files'].items():assert sha(out.parent/n)==h,n
assert release['plan_sha256']==sha(out.parent/'PLAN.json')
assert release['component_sha256']==sha(root/'linear-component-attempt-2/GATE.json')
assert json.loads((root/'linear-component-attempt-2/GATE.json').read_text())['passed']
assert release['helpers_sha256']==sha(out.parent/'HELPERS.json')
helper_binding=json.loads((out.parent/'HELPERS.json').read_text())
assert sha(helper_binding['reviewed_binding'])==helper_binding['reviewed_binding_sha256']
for n,h in helper_binding['files'].items():assert sha(n)==h,n
sys.path.insert(0,str(helpers));import replay_dual as d;import original_user_data as ud;import persistent
sys.path.insert(0,str(prep));import owned
assert owned.replay is d.base
assert json.loads((root/'linear-correctness-attempt-1/REPORT.json').read_text())['passed']
assert json.loads((root/'label-build-attempt-1/PROCESS.json').read_text())['passed']
audit=json.loads((build/'native-metal-audit.json').read_text());binary=build/'bin/cara-metal-rom.app/Contents/MacOS/cara-metal-rom'
revision=subprocess.check_output(['git','-C',str(source),'rev-parse','HEAD'],text=True).strip()
assert audit['source_revision'].startswith('fdf6e088') and audit['cpu_jit_enabled'] and not audit['tracked_source_modified']
# Exact immutable Mac binary is from fdf6e088; current checkout also contains
# later M4 runtime changes. Verify the recorded source bytes against that exact
# Git object, never pretend current HEAD produced this executable. No rebuild.
bound=json.loads((root/'LABEL-ENGINE-SOURCE-READY.json').read_text())
assert bound['revision']==audit['source_revision']
for n,h in bound['files'].items():
    payload=subprocess.check_output(['git','-C',str(source),'show',audit['source_revision']+':'+n])
    assert hashlib.sha256(payload).hexdigest()==h,n
for n in ('tools/mac_runtime.json','tools/mac_metal_restored_profile.json'):
    frozen=subprocess.check_output(['git','-C',str(source),'show',audit['source_revision']+':'+n])
    assert (source/n).read_bytes()==frozen,n
assert not subprocess.check_output(['git','-C',str(source),'status','--porcelain'],text=True).strip()
assert sha(binary)==audit['binary_sha256']
metal=binary;gl=build/'bin/cara'
prior_ready=json.loads((root/'linear-comparison-attempt-1/READY.json').read_text())
assert sha(metal)==prior_ready['binary_sha256']['metal'] and sha(gl)==prior_ready['binary_sha256']['gl']
assert json.loads((root/'label-gl-build-attempt-1/PROCESS.json').read_text())['passed']
for name,checksum in audit['runtime_metal_libraries'].items():assert sha(binary.parent.parent/'Resources'/name)==checksum
apps={}
for name in d.base.APPS:
 p=Path.home()/'Applications'/name/'Contents/Resources/build.json';apps[name]={'manifest':str(p),'sha256':sha(p),'user_dir':json.loads(p.read_text())['user_dir']}
limits={'seconds':180,'entries':25000,'bytes':4*2**30,'json_bytes':16*2**20}
owned.quiet();original=ud.snapshot(apps,owned.quiet,limits)
config=Path('/Volumes/Fast/CaraBuild/cara-m1-restoration-verified-20261202/console-config-comparability/authentic-G1-console-config');config_bytes=config.read_bytes();assert sha(config)=='4a485a0ee58ba7998267b3e510300c2d19037addea47a9a07d5eb3f170155134'
out.mkdir();(out/'ORIGINAL-USER-DATA.json').write_text(json.dumps(original,indent=2)+'\n')
ready={'sequence':[['M1','metal',1],['G1','gl',0]],'binary_sha256':{'metal':sha(metal),'gl':sha(gl)},'checkout_revision':revision,'binary_source_revision':audit['source_revision'],'rom_identity':list(d.base.rom_identity()),'config_sha256':sha(config),'profiles_sha256':{n:sha(source/'tools'/n) for n in ('mac_runtime.json','mac_metal_restored_profile.json')},'installed_apps':apps,'scope':'First matched current-frozen-binary warm CPU/kernel diagnostic: ONE Metalbytes-onlyON then ONE OpenGL only after fullprofilegate. Underhostload, noquietperformanceclaim. Native work/settings unchanged. No85percentidle admission. Normal boot 3000 refreshes with nineteen A presses: title/intro/Gadd lab, not full Gate traversal. Fixed guest CPU100/all4timers, sound/1x/pacing100/frame-skip0. Fresh local shader caches each case; driver warmth unknown. Witness, query oracle, FRAME_COST and Metal API debug layer instrumentation OFF; ordinary runtime validation retained. Rejected fragment reuse OFF. Actual activation proved in the preceding24exact-kernel-pairGPUcomponent and same-binaryOFF/ONfullgame correctness pair; selector and workload unchanged here. Stop first failure, no retry. CPU/tails descriptive underload only; original quiet performance gate not applied or claimed; never sum overlapping scopes.'}
(out/'READY.json').write_text(json.dumps(ready,indent=2)+'\n')
sys.path.insert(0,str(out.parent));from recording import Recorder,phase
tracer='/Volumes/Fast/Applications/Xcode.app/Contents/Developer/usr/bin/xctrace'
options=out.parent/'RECORDING-OPTIONS.json'
cases=[];reference={};allref=None;failure=None
try:
 for label,backend,enabled in ready['sequence']:
  binary=metal if backend=='metal' else gl
  owned.quiet();assert list(d.base.rom_identity())==ready['rom_identity']
  if backend=='gl':
   mp=out/'M1';mg=json.loads((mp/'FINAL-TRACE-GATE.json').read_text());assert mg['passed']and mg['source_ready_sha256']==sha(out.parent/'SOURCE-READY.json')
   for field,name in [('native_result_sha256','NATIVE-RESULT.json'),('toc_sha256','toc.xml'),('signposts_sha256','signposts.xml'),('samples_sha256','samples.xml'),('kernel_stacks_sha256','KERNEL-STACKS.json'),('roi_sample_weights_sha256','CPU-ROI.json'),('analysis_receipt_sha256','analysis/PROCESS.json'),('provisional_gate_sha256','PROVISIONAL-TRACE-GATE.json'),('recorder_result_sha256','RECORDER.json')]:assert mg[field]==sha(mp/name),field
   for name,h in mg['postexit_receipts_sha256'].items():
    receipt=mp/name/'PROCESS.json';assert sha(receipt)==h
    rr=json.loads(receipt.read_text());assert rr['passed']and rr['reaped']and rr['exit']==0 and not rr['cleanup']and not rr['session_members_after_reap']
  assert ud.snapshot(apps,owned.quiet,limits)==original
  assert sha(binary)==ready['binary_sha256'][backend]
  for n,h in ready['profiles_sha256'].items():assert sha(source/'tools'/n)==h
  folder=out/label;folder.mkdir();guest=folder/'guest';guest.mkdir();dst=guest/'nand/data/00000000000000000000000000000000/sysdata/00010017/00000000/config';dst.parent.mkdir(parents=True);dst.write_bytes(config_bytes);dst.chmod(0o600)
  (guest/'inputs.txt').write_text(''.join(f'{f} down A\n{f+6} up A\n' for f in d.PRESSES))
  env=d.host_flags(backend,source,guest,False,False)
  for k in tuple(env):
   if not(k.startswith('CARA_') or k.startswith('SDL_') or k in ('PATH','HOME','TMPDIR','LANG','LC_ALL','USER','LOGNAME','SHELL','__CF_USER_TEXT_ENCODING')):env.pop(k)
  if backend=='metal':env.update(json.loads((source/'tools/mac_metal_restored_profile.json').read_text()))
  env.update(CARA_NATIVE_REPLAY_TASK_COUNTERS='1',CARA_NATIVE_REPLAY_THREAD_CPU='1',CARA_NATIVE_REPLAY_NATIVE_LCD_CAPTURE='1',CARA_METAL_SINGLE_PASS_VERTEX='0',CARA_METAL_CAPTURE_SHARED_SHADOW='0',CARA_METAL_PACK_UPLOAD_RANGES='1',CARA_METAL_LINKED_CONTRACT_CACHE_24='1',CARA_METAL_REUSE_FRAGMENT_TRANSLATION='0',CARA_METAL_REUSE_QUERY_PROOF_GRAPHS='0',CARA_METAL_LINEAR_COLOR_BYTES_ONLY=str(enabled),CARA_METAL_QUEUE_WAIT_TIMELINE='0',CARA_METAL_VERIFY_QUERY_PROOF_GRAPHS='0',CARA_METAL_VERIFY_LINKED_REUSE='0',CARA_METAL_TRACE_LINKED_KEYS='0',CARA_METAL_TRACE_COLD_PSO='0',CARA_NATIVE_PROFILE_2857='0',CARA_METAL_FRAME_COST='0',CARA_METAL_EARLY_PROFILE='0',CARA_METAL_UPLOAD_ARENA_TRACE='0',CARA_METAL_CAPTURE_WITNESS='0',CARA_METAL_VERIFY_CAPTURE='0')
  env.update(CARA_NATIVE_REPLAY_BOUNDARY_SIGNPOSTS='1')
  (folder/'ENVIRONMENT.json').write_text(json.dumps(env,indent=2)+'\n');case={'name':label,'backend':backend,'passed':False}
  try:
   recorder=Recorder(owned,folder,backend,tracer,options)
   original_quiet=owned.quiet
   def checked_quiet(*a,**kw):
    original_quiet(*a,**kw)
    if recorder.failed.is_set():raise RuntimeError('Owned recorder failed')
   owned.quiet=checked_quiet
   native_passed=False
   recorder.start()
   try:
    case['process']=owned.run([str(binary),str(d.base.ROM)]+(['3000'] if backend=='metal' else []),env,folder/'native',240)
    native_passed=True
   finally:
    owned.quiet=original_quiet
    recorder.close(native_passed,original_quiet)
   log=d.base.ANSI.sub('',(folder/'native/process.log').read_text());data=d.summarize(guest,log,case,folder)
   assert not re.search(r'(?:Metal validation error|MTLDebug.*error|METAL_STOP)',log,re.I),'Native Metal validation failure'
   case['guest_persistent']=persistent.persistent_inventory(guest)
   reference_root=(root/'linear-correctness-attempt-1/O1' if backend=='metal' else W/'outputs/cara-m1-query-fallback-cursor-20261210/reuse-comparison-attempt-1/G1')
   if not reference_root.is_dir():raise RuntimeError('Required retained same-renderer reference missing:'+str(reference_root))
   refcase=json.loads((reference_root/'RESULT.json').read_text())
   prior_rows=d.read_ledger(reference_root/'guest',backend)
   prior_pixels={f:d.pixels((d.rgb_metal if backend=='metal' else d.rgb_gl)(reference_root/'guest',f)[0])for f in d.CAPTURES}
   case['retained_same_renderer']=d.compare((prior_rows,prior_pixels),data,refcase,case)
   assert case['retained_same_renderer']['exact_both_lcds_and_work']
   assert case['guest_persistent']==refcase['guest_persistent']
   if backend in reference:
    prior_data,prior_case=reference[backend]
    case['same_renderer']=d.compare(prior_data,data,prior_case,case)
    assert case['same_renderer']['exact_both_lcds_and_work'],'Same renderer state, pixels or full work differ'
    assert case['guest_persistent']==prior_case['guest_persistent'],'Guest files differ'
   else:reference[backend]=(data,case)
   if allref:
    case['cross_renderer']=d.compare(allref[0],data,allref[1],case)
    assert not case['cross_renderer']['state_mismatch_refreshes'] and case['cross_renderer']['guest_sdmc_match']
    assert case['guest_persistent']==allref[1]['guest_persistent']
   else:allref=(data,case)
   case['passed']=True
   (folder/'NATIVE-RESULT.json').write_text(json.dumps(case,indent=2)+'\n')
   phase(owned,[tracer,'export',str(folder/'capture.trace'),'--toc','--output',str(folder/'toc.xml')],folder/'export-toc',60,guard=owned.quiet,outputs=[(folder/'toc.xml',2*2**20)])
   for export_name,schema in [('signposts','os-signpost'),('samples','time-profile')]:
    path=folder/(export_name+'.xml')
    phase(owned,[tracer,'export',str(folder/'capture.trace'),'--xpath','/trace-toc/run[@number="1"]/data/table[@schema="'+schema+'"]','--output',str(path)],folder/('export-'+export_name),60,guard=owned.quiet,outputs=[(path,64*2**20)])
   phase(owned,[sys.executable,str(out.parent/'analyze_profile.py'),label],folder/'analysis',60,guard=owned.quiet)
   provisional=json.loads((folder/'PROVISIONAL-TRACE-GATE.json').read_text());assert provisional['passed']
   reader_receipt=json.loads((folder/'analysis/PROCESS.json').read_text());assert reader_receipt['passed']and reader_receipt['reaped']and reader_receipt['exit']==0 and not reader_receipt['cleanup']and not reader_receipt['session_members_after_reap']
   provisional['analysis_receipt_sha256']=sha(folder/'analysis/PROCESS.json')
   provisional['provisional_gate_sha256']=sha(folder/'PROVISIONAL-TRACE-GATE.json')
   (folder/'FINAL-TRACE-GATE.json').write_text(json.dumps(provisional,indent=2)+'\n')
  except BaseException as e:case['passed']=False;case['failure']=repr(e);case['failure_traceback']=traceback.format_exc();raise
  finally:
   case['original_user_data_unchanged']=ud.snapshot(apps,owned.quiet,limits)==original
   if not case['original_user_data_unchanged']:case['passed']=False
   cases.append(case);(folder/'RESULT.json').write_text(json.dumps(case,indent=2)+'\n')
  assert case['passed'],'Case failed; stop'
except BaseException as e:failure=repr(e);(out/'FAILURE-TRACEBACK.txt').write_text(traceback.format_exc())
finally:
 unchanged=ud.snapshot(apps,owned.quiet,limits)==original
 result={'passed':failure is None and len(cases)==2 and all(c['passed'] for c in cases) and unchanged,'failure':failure,'original_user_data_unchanged':unchanged,'cases':cases,'scope':ready['scope']}
 (out/'REPORT.json').write_text(json.dumps(result,indent=2)+'\n')
print(json.dumps({'passed':result['passed'],'failure':failure,'cases':[{k:c.get(k) for k in ('name','passed')} for c in cases]},indent=2));raise SystemExit(0 if result['passed'] else 1)
