"""ONE OFF/ON correctness pair for the private draw RGB565 composite; no gain assumed."""
from pathlib import Path
import os,sys,json,hashlib,subprocess,time,stat,re
sys.dont_write_bytecode=True
HERE=Path(__file__).resolve().parent;R=HERE.parent
sys.path.insert(0,str(HERE/'helpers'));import replay_dual as d;import original_user_data as ud;import persistent
sys.path.insert(0,str(R/'build-prep'));import owned
assert owned.replay is d.base
sha=lambda p:hashlib.sha256(Path(p).read_bytes()).hexdigest()
source=Path('/Volumes/Fast/GPT/cara-m1-copy-boundary-20261207/cara');build=source.parent/'build';out=R/'m1/draw-display-composite-correctness-attempt-1';assert not out.exists()
probe=R/'m1/copy-boundary-native-attempt-1';assert json.loads((probe/'RESULT.json').read_text())['passed']
for p in ('composite-v4-build-attempt-1','composite-v4-gl-build-attempt-1'):assert json.loads((R/'build-prep'/p/'PROCESS.json').read_text())['passed']
audit=json.loads((build/'native-metal-audit.json').read_text());metal=build/'bin/cara-metal-rom.app/Contents/MacOS/cara-metal-rom';gl=build/'bin/cara';assert sha(metal)==audit['binary_sha256'] and audit['source_revision']=='a915fb3a70083c21725a18afe6470dd0ecb5b185' and not audit['tracked_source_modified']
apps={}
for name in d.base.APPS:
 p=Path.home()/'Applications'/name/'Contents/Resources/build.json';apps[name]={'manifest':str(p),'sha256':sha(p),'user_dir':json.loads(p.read_text())['user_dir']}
limits={'seconds':180,'entries':25000,'bytes':4*2**30,'json_bytes':16*2**20}
owned.quiet();original=ud.snapshot(apps,owned.quiet,limits)
config=Path('/Volumes/Fast/CaraBuild/cara-m1-restoration-verified-20261202/console-config-comparability/authentic-G1-console-config');config_bytes=config.read_bytes();assert hashlib.sha256(config_bytes).hexdigest()=='4a485a0ee58ba7998267b3e510300c2d19037addea47a9a07d5eb3f170155134'
out.mkdir();ready={'renderer_algorithms_changed':'private checked draw RGB565 display composite','sequence':[['O1','metal'],['J1','metal']],'binary_sha256':{'metal':sha(metal),'gl':sha(gl)},'rom_identity':list(d.base.rom_identity()),'config_sha256':hashlib.sha256(config_bytes).hexdigest(),'profiles_sha256':{n:sha(source/'tools'/n) for n in ('mac_runtime.json','mac_metal_restored_profile.json')},'source_revision':audit['source_revision'],'installed_apps':apps,'scope':'ONE same candidate binary Metal OFF/ON correctness and actual nonzero admission only; combined-wait/untracked/geometry0/DEDUP0; no performance claim; JIT100 all4timers/sound/1x/100speed/skip0/normalwork. Local caches fresh eachcase, drivercachewarmth unknown. Instrumented probe OFF; selected captures/task/thread counters retained. No gain assumed.'};(out/'READY.json').write_text(json.dumps(ready,indent=2)+'\n')
cases=[];reference={};allref=None;failure=None
try:
 for label,backend in ready['sequence']:
  owned.quiet();assert list(d.base.rom_identity())==ready['rom_identity'];assert ud.snapshot(apps,owned.quiet,limits)==original
  for n,h in ready['profiles_sha256'].items():assert sha(source/'tools'/n)==h
  binary=metal if backend=='metal' else gl;assert sha(binary)==ready['binary_sha256'][backend]
  folder=out/label;folder.mkdir();guest=folder/'guest';guest.mkdir();dst=guest/'nand/data/00000000000000000000000000000000/sysdata/00010017/00000000/config';dst.parent.mkdir(parents=True);dst.write_bytes(config_bytes);dst.chmod(0o600)
  (guest/'inputs.txt').write_text(''.join(f'{f} down A\n{f+6} up A\n' for f in d.PRESSES))
  env=d.host_flags(backend,source,guest,False,False)
  for k in tuple(env):
   if not(k.startswith('CARA_') or k.startswith('SDL_') or k in ('PATH','HOME','TMPDIR','LANG','LC_ALL','USER','LOGNAME','SHELL','__CF_USER_TEXT_ENCODING')):env.pop(k)
  if backend=='metal':env.update(json.loads((source/'tools/mac_metal_restored_profile.json').read_text()))
  env.update(CARA_METAL_COMMAND_CENSUS='0',CARA_METAL_COPY_BOUNDARY_CENSUS='0',CARA_METAL_FRAME_COST='0',CARA_METAL_EARLY_PROFILE='0',CARA_METAL_API_CPU_OBSERVER='0',CARA_NATIVE_REPLAY_TASK_COUNTERS='1',CARA_NATIVE_REPLAY_THREAD_CPU='1',CARA_NATIVE_REPLAY_BOUNDARY_SIGNPOSTS='0',CARA_NATIVE_REPLAY_NATIVE_LCD_CAPTURE='1')
  env['CARA_METAL_COMBINED_WAIT_POLICY']='0'
  env['CARA_METAL_UNTRACKED_UPLOAD_SOURCES']='0'
  env['CARA_METAL_DRAW_DISPLAY_GEOMETRY']='0'
  env['CARA_METAL_DEDUP_DRAW_PUBLICATIONS']='0'
  env['CARA_METAL_JOIN_DRAW_DISPLAY']='1' if label=='J1' else '0'
  env['CARA_METAL_JOIN_DRAW_DISPLAY_DECLINE_EVIDENCE']='1' if label=='J1' else '0'
  (folder/'ENVIRONMENT.json').write_text(json.dumps(env,indent=2)+'\n');case={'name':label,'backend':backend,'passed':False,'native_runs':0}
  try:
   receipt=owned.run([str(binary),str(d.base.ROM)]+(['3000'] if backend=='metal' else []),env,folder/'native',240);case['process']=receipt
   log=d.base.ANSI.sub('',(folder/'native/process.log').read_text());data=d.summarize(guest,log,case,folder);case['guest_persistent']=persistent.persistent_inventory(guest)
   if backend=='metal':
    assert not(guest/'metal-command-census.csv').exists()
    expected_policy='false'
    assert 'Native Metal combined wait policy='+expected_policy in log
    assert 'Native Metal submission window=8 adaptive=true' in log
    case['combined_wait_active']=False
    witnesses=re.findall(r'Metal upload tracking family=(arena|snapshot) buffer_mode=(-?\d+) texture_mode=(-?\d+) matched=(true|false)',log)
    assert len(witnesses)==2 and {x[0] for x in witnesses}=={'arena','snapshot'}
    for family,bm,tm,matched in witnesses:assert int(bm)==2 and int(tm)==(-1 if family=='arena' else 2) and matched=='true'
    report=guest/'metal-draw-display-joint.csv'
    if label!='J1':assert not report.exists() and not(guest/'metal-draw-display-declines.csv').exists()
    for f in d.CAPTURES:
     a=d.base.checkpoint(guest,f);b=d.base.checkpoint(probe/'guest',f)
     for n in ('metal-benchmark-frame.bgra','metal-benchmark-frame.json'):assert sha(a/n)==sha(b/n)
   if allref:
    cmp=d.compare(allref[0],data,allref[1],case);case['cross_renderer']=cmp
    assert not cmp['state_mismatch_refreshes'] and cmp['guest_sdmc_match']
    assert case['guest_persistent']==allref[1]['guest_persistent']
   else:allref=(data,case)
   if backend in reference:
    cmp=d.compare(reference[backend][0],data,reference[backend][1],case);case['same_renderer']=cmp
    assert cmp['exact_both_lcds_and_work'] and case['guest_persistent']==reference[backend][1]['guest_persistent']
   else:reference[backend]=(data,case)
   case['correctness_passed']=True
   if label=='J1':
    from read_joint_display import read_joint
    from read_joint_declines import read_declines
    case['joint_declines']=read_declines(guest/'metal-draw-display-declines.csv')
    case['joint_display']=read_joint(guest/'metal-draw-display-joint.csv')
    assert case['joint_declines']['record_rejection_observations']==case['joint_display']['record_reject']
    assert case['joint_declines']['authority_slot0_observations']==case['joint_display']['authority_reject']
   case['passed']=True
  except BaseException as e:case['passed']=False;case['failure']=repr(e);raise
  finally:
   pp=folder/'native/PROCESS.json';process=json.loads(pp.read_text()) if pp.exists() else {};case['native_runs']=int((folder/'native/LAUNCH.json').exists() or process.get('pid') is not None)
   if process:case['process']=process
   try:
    case['original_user_data_unchanged']=ud.snapshot(apps,owned.quiet,limits)==original
    if not case['original_user_data_unchanged']:case['passed']=False;case['failure']='Original installed userdata changed'
   except BaseException as e:case['passed']=False;case['original_data_check_error']=repr(e)
   cases.append(case)
   (folder/'RESULT.json').write_text(json.dumps(case,indent=2)+'\n')
  if not case['passed']:raise RuntimeError('Case failed; preserve '+label)
except BaseException as e:failure=repr(e);raise
finally:
 unchanged=None;error=None
 try:unchanged=ud.snapshot(apps,owned.quiet,limits)==original
 except BaseException as e:error=repr(e)
 passed=failure is None and len(cases)==2 and unchanged is True
 (out/'REPORT.json').write_text(json.dumps({'passed':passed,'failure':failure,'original_data_unchanged':unchanged,'original_data_check_error':error,'cases':cases,'scope':ready['scope'],'cross_renderer_pixel_limit':'Cross-renderer pixels are checked and differences reported, not asserted exact; Metal/reference and repeated same-renderer captures must be byte-exact.'},indent=2)+'\n')
if not passed:raise RuntimeError('Comparison failed; preserve all cases')
print(json.dumps({'passed':True,'output':str(out),'cases':[{k:c[k] for k in ('name','stats')} for c in cases]}))
