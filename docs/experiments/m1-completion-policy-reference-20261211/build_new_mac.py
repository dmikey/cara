from pathlib import Path
import sys,json,hashlib,subprocess,os
sys.dont_write_bytecode=True
r=Path(__file__).resolve().parent;sha=lambda p:hashlib.sha256(Path(p).read_bytes()).hexdigest();ready=json.loads((r/'MAC-ENGINE-BUILD-READY.json').read_text());release=json.loads((r/'MAC-ENGINE-BUILD-RELEASE.json').read_text());assert release['released']and release['source_ready_sha256']==sha(r/'MAC-ENGINE-BUILD-READY.json')
for p,h in ready['files'].items():assert sha(p)==h,p
repo=Path(ready['source']);build=Path(ready['build_dir']);assert not build.exists();assert subprocess.check_output(['git','-C',str(repo),'rev-parse','HEAD'],text=True).strip()==ready['revision'];assert not subprocess.check_output(['git','-C',str(repo),'status','--porcelain'],text=True).strip()
prep=Path(ready['prep']);sys.path.insert(0,str(prep));import owned
owned.quiet();env=ready['environment'];out=r/'engine-build-attempt-1';out.mkdir(exist_ok=False)
for name,argv,seconds in ready['stages']:
 receipt=owned.run(argv,env,out/name,seconds)
 assert receipt['passed']and receipt['reaped']and not receipt['cleanup']and not receipt['session_members_after_reap']
 for p,h in ready['files'].items():assert sha(p)==h,p
 assert subprocess.check_output(['git','-C',str(repo),'rev-parse','HEAD'],text=True).strip()==ready['revision'];assert not subprocess.check_output(['git','-C',str(repo),'status','--porcelain'],text=True).strip()
 print(name,'PASS',round(receipt['native_or_stage_launch_to_observed_reap_seconds'],3),flush=True)
assert json.loads((r/'BINARY-READY.json').read_text())['passed']
