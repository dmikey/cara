from pathlib import Path
import json,hashlib,sys,re,traceback,subprocess
sys.dont_write_bytecode=True
r=Path(__file__).resolve().parent;sha=lambda p:hashlib.sha256(Path(p).read_bytes()).hexdigest()
ready=json.loads((r/'LOADER-SOURCE-READY.json').read_text());release=json.loads((r/'LOADER-RELEASE.json').read_text());assert release['released'] and release['source_ready_sha256']==sha(r/'LOADER-SOURCE-READY.json')
def verify():
 for p,h in ready['files'].items():assert sha(p)==h,p
verify();p=json.loads((r/'LOADER-PLAN.json').read_text())
def source_identity():
 assert subprocess.check_output(['git','-C',p['source'],'rev-parse','--short=8','HEAD'],text=True).strip()==p['source_revision']
 actual=set(subprocess.check_output(['git','-C',p['source'],'diff','--name-only'],text=True).splitlines())
 expected={'emulator/src/video_core/renderer_metal/pica_metal_native_draw_lane.h','emulator/src/video_core/renderer_metal/pica_metal_native_draw_lane.mm'}
 assert actual==expected,actual
 untracked=set(subprocess.check_output(['git','-C',p['source'],'ls-files','--others','--exclude-standard'],text=True).splitlines());assert untracked=={'emulator/src/video_core/renderer_metal/pica_metal_private_linear_byte_output.h'},untracked
source_identity();sys.path.insert(0,p['prep']);import owned
owned.quiet();attempt=Path(p['attempt']);attempt.mkdir(exist_ok=False);gate={'passed':False,'source_ready_sha256':sha(r/'LOADER-SOURCE-READY.json')}
try:
 owned.run([ready['python'],'-B',str(r/'compile_loader.py')],p['environment'],attempt/'compile',p['bounds']['compile_s']);verify();source_identity()
 owned.run([ready['python'],'-B',str(r/'audit_loader.py')],p['environment'],attempt/'audit',15);verify();source_identity()
 binary=Path(p['native_argv'][0]);assert binary.is_file();binary_sha=sha(binary);assert json.loads((attempt/'LOADER-AUDIT.json').read_text())['passed']
 owned.run(p['native_argv'],p['environment'],attempt/'gpu',p['bounds']['gpu_component_s']);verify();source_identity();assert sha(binary)==binary_sha
 log=(attempt/'gpu/process.log').read_text();matches=re.findall(r'^DIAGNOSTIC_COMPLETE private_pairs=1 exact_cpu_exports=6 checks=(\d+) synthetic_data=1 original_kernel=1 no_gameplay_timing=1 no_full_component_pass=1$',log,re.M);assert len(matches)==1 and int(matches[0])>=30
 assert not re.search(r'(ERROR: AddressSanitizer|runtime error:|Metal Validation Error|failed assertion)',log,re.I)
 receipts={name:json.loads((attempt/name/'PROCESS.json').read_text()) for name in ['compile','audit','gpu']};assert all(x['passed'] and x['reaped'] and x['exit']==0 and not x['cleanup'] and not x['session_members_after_reap'] for x in receipts.values())
 gate.update(passed=True,checks=int(matches[0]),diagnostic_gpu_pairs=1,explicit_cpu_exports=6,no_full_component_pass=True,binary_sha256=binary_sha,process_receipt_sha256={name:sha(attempt/name/'PROCESS.json') for name in receipts},scope=p['scope'])
except BaseException as e:gate.update(failure=repr(e),failure_traceback=traceback.format_exc());raise
finally:(attempt/'GATE.json').write_text(json.dumps(gate,indent=2)+'\n')
print('Completed bounded Private-output diagnostic only',flush=True)
