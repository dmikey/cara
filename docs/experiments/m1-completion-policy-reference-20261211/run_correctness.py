"""First warm dependency-boundary diagnostic; no algorithm change or quiet timing."""
from pathlib import Path
import sys,os,json,hashlib,subprocess,re,traceback
sys.dont_write_bytecode=True
W=Path('/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3')
prior=W/'outputs/cara-parallel-resume-20261207';prep=prior/'build-prep';helpers=prior/'runtime-prep/helpers'
assert json.loads((Path('/Volumes/Fast/GPT/cara-m1-private-byte-output-20261209/artifacts/submit-wait-20261210/linear-component-attempt-2/GATE.json')).read_text())['passed']
source=Path('/Volumes/Fast/GPT/cara-m1-private-byte-output-20261209/cara');build=source.parent/'build-mac-policy-reference-20261211';root=source.parent/'artifacts/m1-completion-policy-reference-20261211';out=root/'correctness-attempt-1'
sha=lambda p:hashlib.sha256(Path(p).read_bytes()).hexdigest()
assert not out.exists()
release=json.loads((root/'CORRECTNESS-RELEASE.json').read_text());assert release['released']and release['runner_sha256']==sha(__file__)
assert release['source_ready_sha256']==sha(root/'CORRECTNESS-SOURCE-READY.json')
binding=json.loads((root/'CORRECTNESS-SOURCE-READY.json').read_text())
for p,h in binding['files'].items():assert sha(p)==h,p
helper_binding=json.loads((root/'CORRECTNESS-HELPERS.json').read_text())
for p,h in helper_binding['files'].items():assert sha(p)==h,p
sys.path.insert(0,str(helpers));import replay_dual as d;import original_user_data as ud;import persistent
sys.path.insert(0,str(prep));import owned
assert owned.replay is d.base
assert json.loads((root/'BINARY-READY.json').read_text())['passed']
assert release['binary_ready_sha256']==sha(root/'BINARY-READY.json')
for stage in ['configure','metal','gl','audit']:
 receipt=json.loads((root/'engine-build-attempt-1'/stage/'PROCESS.json').read_text());assert receipt['passed']and receipt['reaped']and not receipt['cleanup']and not receipt['session_members_after_reap']
audit=json.loads((build/'native-metal-audit.json').read_text());binary=build/'bin/cara-metal-rom.app/Contents/MacOS/cara-metal-rom'
revision=subprocess.check_output(['git','-C',str(source),'rev-parse','HEAD'],text=True).strip()
assert revision.startswith('0bfe663a') and audit['source_revision']==revision and audit['cpu_jit_enabled'] and not audit['tracked_source_modified']
assert not subprocess.check_output(['git','-C',str(source),'status','--porcelain'],text=True).strip()
assert sha(binary)==audit['binary_sha256']
for name,checksum in audit['runtime_metal_libraries'].items():assert sha(binary.parent.parent/'Resources'/name)==checksum
apps={}
for name in d.base.APPS:
 p=Path.home()/'Applications'/name/'Contents/Resources/build.json';apps[name]={'manifest':str(p),'sha256':sha(p),'user_dir':json.loads(p.read_text())['user_dir']}
limits={'seconds':180,'entries':25000,'bytes':4*2**30,'json_bytes':16*2**20}
owned.quiet();original=ud.snapshot(apps,owned.quiet,limits)
config=Path('/Volumes/Fast/CaraBuild/cara-m1-restoration-verified-20261202/console-config-comparability/authentic-G1-console-config');config_bytes=config.read_bytes();assert sha(config)=='4a485a0ee58ba7998267b3e510300c2d19037addea47a9a07d5eb3f170155134'
out.mkdir();(out/'ORIGINAL-USER-DATA.json').write_text(json.dumps(original,indent=2)+'\n')
ready={'sequence':[['O1',0],['S1',1]],'binary_sha256':sha(binary),'revision':revision,'rom_identity':list(d.base.rom_identity()),'config_sha256':sha(config),'profiles_sha256':{n:sha(source/'tools'/n) for n in ('mac_runtime.json','mac_metal_restored_profile.json')},'installed_apps':apps,'scope':'FirstnewMac0bfesamebinarycompletion-referenceOFF/ONcorrectnesspair afterexactshared104CPUproof+actualMaccodegen+newnormalFPengineaudit. Bytes-only1/restoredrenderer/packing/cache24samebotharms; captured/Shared/query/fragmentexperimentsOFF. Noquietperformanceclaim. Normalboot3000refreshes/nineteenA presses. Title/intro/Gadd lab, not full Gate traversal. Fixed guestCPU100/all4timers/sound/1x/pacing100/frameSkipOFF. Fresh local caches; driver warmth unknown. Existing witness/frame-cost/early-profile ON, queuewaittimelineOFF; actualbytes-onlycount andavoidedtexturepayloadpositiveBOTH; actualnonnullpolicybranchmarkerexactOFF0/ON1required, exact counter snapshots2856/2857 and cold pair/PSO frame logs, original LCD schedule unchanged; current successful read totals/state/work/files/selected pixels must match retained control. Oracle/API debug layer OFF, original runtime correctness/error checks remain. HOST-only diagnostic phase snapshots; no performance adoption. Fragment cache OFF. New guest artifacts onFast; same workload/capture schedule; no previous-timing comparison. No performance claim. Stop first failure, no automatic retry.'}
(out/'READY.json').write_text(json.dumps(ready,indent=2)+'\n')
cases=[];reference=None;failure=None
try:
 for label,enabled in ready['sequence']:
  owned.quiet();assert list(d.base.rom_identity())==ready['rom_identity']
  assert ud.snapshot(apps,owned.quiet,limits)==original
  assert sha(binary)==ready['binary_sha256']
  for n,h in ready['profiles_sha256'].items():assert sha(source/'tools'/n)==h
  folder=out/label;folder.mkdir();guest=folder/'guest';guest.mkdir();dst=guest/'nand/data/00000000000000000000000000000000/sysdata/00010017/00000000/config';dst.parent.mkdir(parents=True);dst.write_bytes(config_bytes);dst.chmod(0o600)
  (guest/'inputs.txt').write_text(''.join(f'{f} down A\n{f+6} up A\n' for f in d.PRESSES))
  env=d.host_flags('metal',source,guest,False,False)
  for k in tuple(env):
   if not(k.startswith('CARA_') or k.startswith('SDL_') or k in ('PATH','HOME','TMPDIR','LANG','LC_ALL','USER','LOGNAME','SHELL','__CF_USER_TEXT_ENCODING')):env.pop(k)
  env.update(json.loads((source/'tools/mac_metal_restored_profile.json').read_text()))
  env.update(CARA_NATIVE_REPLAY_TASK_COUNTERS='1',CARA_NATIVE_REPLAY_THREAD_CPU='1',CARA_NATIVE_REPLAY_NATIVE_LCD_CAPTURE='1',CARA_METAL_SINGLE_PASS_VERTEX='0',CARA_METAL_CAPTURE_SHARED_SHADOW='0',CARA_METAL_PACK_UPLOAD_RANGES='1',CARA_METAL_LINKED_CONTRACT_CACHE_24='1',CARA_METAL_REUSE_FRAGMENT_TRANSLATION='0',CARA_METAL_REUSE_QUERY_PROOF_GRAPHS='0',CARA_METAL_VERIFY_QUERY_PROOF_GRAPHS='0',CARA_METAL_QUEUE_WAIT_TIMELINE='0',CARA_METAL_LINEAR_COLOR_BYTES_ONLY='1',CARA_PICA_COMPLETION_POLICY_REFERENCE=str(enabled),CARA_METAL_VERIFY_LINKED_REUSE='0',CARA_METAL_TRACE_LINKED_KEYS='0',CARA_METAL_CAPTURE_WITNESS='1',CARA_METAL_VERIFY_CAPTURE='0',CARA_METAL_UPLOAD_ARENA_TRACE='0',CARA_NATIVE_PROFILE_2857='1',CARA_METAL_TRACE_COLD_PSO='1',CARA_METAL_FRAME_COST='1',CARA_METAL_EARLY_PROFILE='1',CARA_COMPAT_CAPTURE_INTERVAL='800')
  (folder/'ENVIRONMENT.json').write_text(json.dumps(env,indent=2)+'\n');case={'name':label,'backend':'metal','passed':False}
  try:
   case['process']=owned.run([str(binary),str(d.base.ROM),'3000'],env,folder/'native',240)
   log=d.base.ANSI.sub('',(folder/'native/process.log').read_text());data=d.summarize(guest,log,case,folder)
   marks=re.findall(r'HW\.GPU <Info>[^\n]*PICA completion policy reference enabled=(true|false|0|1)(?=\s|$)',log)
   assert len(marks)==1,'Missing/ambiguous actual completion-reference branch marker'
   actual={'true':1,'false':0,'1':1,'0':0}[marks[0]]
   assert actual==enabled,'Actual policy-reference branch differs from requested case'
   case['actual_completion_reference']={'raw_marker_value':marks[0],'enabled':actual,'source':'Actualnon-nullcompletion_policybranchinsideProcessCommandList; notenvironmentfallback'}
   pattern=r'Single pass vertex witness hits=(\d+) misses=(\d+) borrowed=(\d+) fallback=(\d+) observed=(\d+) copied=(\d+) verified=(\d+) gpu_hits=(\d+) gpu_binds=(\d+) texture_uploads=(\d+) upload_bytes=(\d+) read_ranges=(\d+) read_bytes=(\d+) failures=(\d+)'
   hit=re.findall(pattern,log);assert len(hit)==1,'Missing/ambiguous single-pass witness'
   fields=('hits','misses','borrowed','fallback','observed','copied','verified','gpu_hits','gpu_binds','texture_uploads','upload_bytes','read_ranges','read_bytes','failures')
   case['witness']=dict(zip(fields,map(int,hit[0])));witness=case['witness']
   assert witness['failures']==0 and witness['read_ranges']>0 and witness['read_bytes']>0
   assert all(witness[k]==0 for k in ('hits','misses','borrowed','fallback','observed','copied','verified','gpu_hits','gpu_binds'))
   assert all((guest/('profile-'+str(f))/'metal-binding-profile.csv').is_file() for f in (2856,2857))
   assert not re.search(r'(?:Metal validation error|MTLDebug.*error|METAL_STOP)',log,re.I),'Native Metal validation failure'
   case['guest_persistent']=persistent.persistent_inventory(guest)
   if reference:
    case['comparison']=d.compare(reference[0],data,reference[1],case)
    assert case['comparison']['exact_both_lcds_and_work'],'OFF/ON state, pixels or full work differ'
    assert case['guest_persistent']==reference[1]['guest_persistent'],'Guest files differ'
    assert all(case['witness'][k]==reference[1]['witness'][k] for k in ('read_ranges','read_bytes','texture_uploads','upload_bytes')),'Current guest observations differ'
   else:
    qroot=source.parent/'artifacts/m1-current-warm-cpu-profile-20261211/runtime-attempt-1/M1';qcase=json.loads((qroot/'RESULT.json').read_text())
    prior_process=qcase['process'];assert qcase['passed']and prior_process['passed']and prior_process['reaped']and prior_process['exit']==0 and not prior_process['cleanup']and not prior_process['session_members_after_reap']
    prior_rows=d.read_ledger(qroot/'guest','metal');prior_pixels={f:d.pixels(d.rgb_metal(qroot/'guest',f)[0]) for f in d.CAPTURES}
    case['retained_reference']=d.compare((prior_rows,prior_pixels),data,qcase,case)
    assert case['retained_reference']['exact_both_lcds_and_work'] and case['guest_persistent']==qcase['guest_persistent']
    assert witness['read_ranges']==3114508 and witness['read_bytes']==21441703910
    reference=(data,case)
   spans={x['phase']:int(x['calls']) for x in __import__('csv').DictReader((guest/'metal-binding-profile.csv').open())}
   case['linear_bytes']={k:spans[k] for k in ('display_linear_buffer_only','display_linear_texture_bytes_avoided')}
   assert case['linear_bytes']['display_linear_buffer_only']>0
   assert case['linear_bytes']['display_linear_texture_bytes_avoided']>0
   if reference and case is not reference[1]:assert case['linear_bytes']==reference[1]['linear_bytes'],'Bytes-only GPU work changed'
   case['passed']=True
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
print(json.dumps({'passed':result['passed'],'failure':failure,'cases':[{k:c.get(k) for k in ('name','passed','witness')} for c in cases]},indent=2));raise SystemExit(0 if result['passed'] else 1)
