from pathlib import Path
import json,hashlib,sys,subprocess,re,traceback
sys.dont_write_bytecode=True
r=Path(__file__).resolve().parent;sha=lambda p:hashlib.sha256(Path(p).read_bytes()).hexdigest();ready=json.loads((r/'CPU-SDK-SOURCE-READY.json').read_text());release=json.loads((r/'CPU-SDK-RELEASE.json').read_text());assert release['released'] and release['source_ready_sha256']==sha(r/'CPU-SDK-SOURCE-READY.json')
def verify():
 for p,h in ready['files'].items():assert sha(p)==h,p
verify();p=json.loads((r/'CPU-SDK-PLAN.json').read_text());assert subprocess.check_output(['git','-C',p['source'],'rev-parse','--short=8','HEAD'],text=True).strip()==p['source_revision'];sys.path.insert(0,p['prep']);import owned
owned.quiet();attempt=Path(p['attempt']);attempt.mkdir(exist_ok=False);gate={'passed':False,'source_ready_sha256':sha(r/'CPU-SDK-SOURCE-READY.json')}
try:
 owned.run(p['compile_argv'],p['environment'],attempt/'compile',p['bounds']['compile_s']);verify();binary=attempt/'unit';binary_sha=sha(binary);counts={}
 for case in p['cases']:
  env=dict(p['environment'],CARA_METAL_PRIVATE_BYTE_OBSERVER=case['observer']);owned.run([str(binary),case['observer']],env,attempt/case['name'],p['bounds']['case_s']);verify();assert sha(binary)==binary_sha
  log=(attempt/case['name']/'process.log').read_text();m=re.findall(r'^PASS observer_cpu_mode='+case['observer']+r' checks=(\d+) synthetic_ledger=1 real_host_clocks='+case['observer']+r' no_gpu=1 no_guest=1$',log,re.M);assert len(m)==1 and int(m[0])>=case['minimum_checks'];counts[case['name']]=int(m[0]);assert not re.search(r'(ERROR: AddressSanitizer|runtime error:)',log,re.I)
 receipts={name:json.loads((attempt/name/'PROCESS.json').read_text()) for name in ['compile','DISABLED','ENABLED']};assert all(x['passed'] and x['reaped'] and x['exit']==0 and not x['cleanup'] and not x['session_members_after_reap'] for x in receipts.values());gate.update(passed=True,checks=counts,binary_sha256=binary_sha,process_receipt_sha256={name:sha(attempt/name/'PROCESS.json') for name in receipts},scope=p['scope'])
except BaseException as e:gate.update(failure=repr(e),failure_traceback=traceback.format_exc());raise
finally:(attempt/'GATE.json').write_text(json.dumps(gate,indent=2)+'\n')
print('PASS observer CPU state tests only',flush=True)
