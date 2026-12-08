from pathlib import Path
import os,sys,json,hashlib,shutil,re,time,stat,subprocess
sys.dont_write_bytecode=True
HERE=Path(__file__).resolve().parent;R=HERE.parent
sys.path.insert(0,str(HERE/'helpers'));import replay_dual as d;import original_user_data as ud;import persistent
sys.path.insert(0,str(R/'build-prep'));import owned
assert owned.replay is d.base and Path(d.base.__file__).resolve()==HERE/'helpers/replay.py'
sys.path.insert(0,str(HERE));import read_policy
sha=lambda p:hashlib.sha256(Path(p).read_bytes()).hexdigest()
source=Path('/Volumes/Fast/GPT/cara-m1-copy-boundary-20261207/cara');build=source.parent/'build';binary=build/'bin/cara-metal-rom.app/Contents/MacOS/cara-metal-rom';out=R/'m1/draw-display-geometry-native-attempt-1';assert not out.exists()
assert json.loads((R/'build-prep/geometry-build-attempt-1/PROCESS.json').read_text())['passed']
audit=json.loads((build/'native-metal-audit.json').read_text());assert audit['cpu_jit_enabled'] and not audit['tracked_source_modified'] and audit['source_revision']=='8aeb5429ac3a99f759e56fe338ca962b90531ec2' and audit['binary_sha256']==sha(binary)
apps={}
for name in d.base.APPS:
 p=Path.home()/'Applications'/name/'Contents/Resources/build.json';apps[name]={'manifest':str(p),'sha256':sha(p),'user_dir':json.loads(p.read_text())['user_dir']}
owned.quiet();original=ud.snapshot(apps,owned.quiet,{'seconds':180,'entries':25000,'bytes':4*2**30,'json_bytes':16*2**20})
config=Path('/Volumes/Fast/CaraBuild/cara-m1-restoration-verified-20261202/console-config-comparability/authentic-G1-console-config');assert config.stat().st_size==32768 and sha(config)=='4a485a0ee58ba7998267b3e510300c2d19037addea47a9a07d5eb3f170155134'
out.mkdir();guest=out/'guest';guest.mkdir();q=guest/'nand/data/00000000000000000000000000000000/sysdata/00010017/00000000/config';q.parent.mkdir(parents=True);q.write_bytes(config.read_bytes());q.chmod(0o600)
(guest/'inputs.txt').write_text(''.join(f'{f} down A\n{f+6} up A\n' for f in d.PRESSES))
env=d.host_flags('metal',source,guest,False,False)
for k in tuple(env):
 if not (k.startswith('CARA_') or k.startswith('SDL_') or k in ('PATH','HOME','TMPDIR','LANG','LC_ALL','USER','LOGNAME','SHELL','__CF_USER_TEXT_ENCODING')):env.pop(k)
env.update(json.loads((source/'tools/mac_metal_restored_profile.json').read_text()))
env.update(CARA_METAL_COMMAND_CENSUS='0',CARA_METAL_COPY_BOUNDARY_CENSUS='0',CARA_METAL_DRAW_DISPLAY_GEOMETRY='1',CARA_METAL_COMBINED_WAIT_POLICY='0',CARA_METAL_UNTRACKED_UPLOAD_SOURCES='0',CARA_METAL_POLICY_WITNESS='1',CARA_METAL_FRAME_COST='0',CARA_METAL_API_CPU_OBSERVER='0',CARA_METAL_EARLY_PROFILE='0',CARA_NATIVE_REPLAY_TASK_COUNTERS='1',CARA_NATIVE_REPLAY_THREAD_CPU='1',CARA_NATIVE_REPLAY_BOUNDARY_SIGNPOSTS='0',CARA_NATIVE_REPLAY_NATIVE_LCD_CAPTURE='1')
for k in ('CARA_METAL_FRAME_COST','CARA_METAL_EARLY_PROFILE','CARA_METAL_ENCODER_WORKER','CARA_METAL_INPUT_RESIDENCY_ANCHOR','CARA_METAL_FILL_UNIFORMS_IN_PLACE','CARA_METAL_DISPLAY_CROP_INPUT_POOL'):assert env.get(k,'0')=='0'
# Exact projection of the source's overwrite=0 startup defaults, not a policy change.
policy_header=source/'emulator/src/common/apple_metal_policy.h';policy_source=policy_header.read_text();block=policy_source.split('AppleMetalDefaultOptions[]{',1)[1].split('};',1)[0];defaults=re.findall(r'"(CARA_[A-Z0-9_]+)"',block);assert len(defaults)==42
expected_postinit=dict(env)
for key in defaults:expected_postinit.setdefault(key,'1')
memory=int(subprocess.check_output(['/usr/sbin/sysctl','-n','hw.memsize'],text=True,timeout=5));model=subprocess.check_output(['/usr/sbin/sysctl','-n','hw.machine'],text=True,timeout=5).strip();assert model!='iPad16,3'
if memory>=6*2**30:
 expected_postinit.setdefault('CARA_METAL_CACHE_LARGE_TEXTURE_SNAPSHOTS','1');expected_postinit.setdefault('CARA_METAL_EIGHT_UPLOAD_PAGES','1')
expected_postinit.setdefault('CARA_METAL_ADAPTIVE_QUEUE','1')
for key in ('CARA_METAL_REUSE_EXACT_LUT_IMAGES','CARA_METAL_QUEUE_PENDING_DEPTH_EXPORT','CARA_METAL_REUSE_UNIFORM_UPLOADS'):expected_postinit.setdefault(key,'1')
ref=Path('/Volumes/Fast/CaraBuild/cara-m1-restoration-verified-20261202/runtime-fixed-console-1/S1/guest');reference_files={str(ref/'native-replay-ledger.csv'):sha(ref/'native-replay-ledger.csv')}
for f in d.CAPTURES:
 for name in ('metal-benchmark-frame.bgra','metal-benchmark-frame.json'):
  path=d.base.checkpoint(ref,f)/name;reference_files[str(path)]=sha(path)
reference_persistent=persistent.persistent_inventory(ref)
ready={'source_revision':audit['source_revision'],'binary_sha256':sha(binary),'environment':env,'rom_identity':list(d.base.rom_identity()),'installed_apps':apps,'original_user_data':original,'postinit_policy_projection':expected_postinit,'physical_memory_bytes':memory,'host_machine':model,'policy_source_sha256':sha(policy_header),'reference_files':reference_files,'source_probe':'draw-display-geometry-source-v1/SOURCE-READY.json','scope':'ONE new missing displaygeometry capture normalboot3000/19A; no old commandcensus/optimization/timingclaim. Priorcandidates0. Originalselectedguestwork/state/persistent and bothLCDs required.'}
(out/'READY.json').write_text(json.dumps(ready,indent=2)+'\n');result={'passed':False,'native_runs':0,'native_launch_requested':False}
try:
 result['native_launch_requested']=True
 receipt=owned.run([str(binary),str(d.base.ROM),'3000'],env,out/'native',240);result['native_runs']=1;result['process']=receipt
 keys=json.loads((HERE/'POLICY-INVENTORY.json').read_text())['keys'];critical={'schema':1,'jit':1,'internal_scale':1,'guest_clock':100,'adaptive_guest_cpu':0,'critical_completed_predecessors':1,'critical_completed_writers':0,'actual_draw_group_limit':64}
 result['policy']=read_policy.read(guest/'metal-policy-postinit.csv',HERE/'POLICY-INVENTORY.json',{k:expected_postinit.get(k) for k in keys},critical)
 log=d.base.ANSI.sub('',(out/'native/process.log').read_text());case={'backend':'metal','process':receipt};data=d.summarize(guest,log,case,out);result['case']=case
 # Old selected visual references are exact bytes recovered from Dec2, not timing controls.
 for path,h in reference_files.items():assert sha(path)==h
 for f in d.CAPTURES:
  x=d.base.checkpoint(guest,f);y=d.base.checkpoint(ref,f)
  for n in ('metal-benchmark-frame.bgra','metal-benchmark-frame.json'):assert sha(x/n)==sha(y/n),(f,n)
 ledger=d.read_ledger(ref,'metal');assert all({k:a[k] for k in d.STATE}=={k:b[k] for k in d.STATE} for a,b in zip(ledger,data[0])), 'Historical gueststate/work mismatch'
 result['guest_persistent_match']=persistent.persistent_inventory(guest)==reference_persistent;assert result['guest_persistent_match']
 assert ud.snapshot(apps,owned.quiet,{'seconds':180,'entries':25000,'bytes':4*2**30,'json_bytes':16*2**20})==original
 assert not(guest/'metal-command-census.csv').exists()
 from read_display_geometry import read_geometry
 summary=read_geometry(guest/'metal-draw-display-geometry.csv');(out/'GEOMETRY-SUMMARY.json').write_text(json.dumps(summary,indent=2)+'\n');result['passed']=True
except BaseException as e:result['failure']=repr(e);raise
finally:
 process_path=out/'native/PROCESS.json';process=json.loads(process_path.read_text()) if process_path.exists() else {}
 result['native_runs']=int((out/'native/LAUNCH.json').exists() or process.get('pid') is not None)
 try:
  actual=ud.snapshot(apps,owned.quiet,{'seconds':180,'entries':25000,'bytes':4*2**30,'json_bytes':16*2**20})
  result['original_user_data_unchanged']=actual==original
  if actual!=original:result['passed']=False;result['failure']=result.get('failure','')+'; original installed data changed'
 except BaseException as e:
  result['passed']=False;result['original_user_data_verification_error']=repr(e)
 (out/'RESULT.json').write_text(json.dumps(result,indent=2)+'\n')
if not result['passed']:raise RuntimeError('Probe failed; preserved RESULT.json')
print(json.dumps({'passed':result['passed'],'output':str(out)}))
