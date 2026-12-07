from pathlib import Path
import sys,json,hashlib,runpy,subprocess
H=Path(__file__).resolve().parent;R=H.parent
sys.path.insert(0,str(H/'helpers'));import replay_dual as d
sys.path.insert(0,str(R/'build-prep'));import owned
assert owned.replay is d.base
sha=lambda p:hashlib.sha256(Path(p).read_bytes()).hexdigest()
f=H/'JOINT-COMPARISON-V5-SOURCE-READY.json'
assert sha(f)=='62e0ef5573d360562d5e5ce9c803a7b64cccf0a81eb14064e2124eb20f245bc6'
j=json.loads(f.read_text());peer=H/'JOINT-COMPARISON-V5-INDEPENDENT-REVIEW.json';v=json.loads(peer.read_text());assert v['passed'] and v['source_ready_sha256']==sha(f)
for n,h in j['files'].items():assert sha(H/n)==h,n
assert sha(j['supervisor']['path'])==j['supervisor']['sha256']
s=Path('/Volumes/Fast/GPT/cara-m1-copy-boundary-20261207/cara');b=s.parent/'build'
assert subprocess.check_output(['git','-C',str(s),'rev-parse','HEAD'],text=True).strip()==j['source_revision']
assert not subprocess.check_output(['git','-C',str(s),'status','--porcelain'])
cp=R/'m1/draw-display-composite-source-v5';assert sha(cp/'SOURCE-READY.json')==j['engine_source_ready_sha256']
c=json.loads((cp/'SOURCE-READY.json').read_text())
for n,h in c['files'].items():assert sha(cp/n)==h
for n,h in c['files'].items():
 if n.startswith('overlay/'):assert sha(s/n[8:])==h
assert sha(b/'native-metal-audit.json')==j['build_audit_sha256']
assert sha(b/'bin/cara-metal-rom.app/Contents/MacOS/cara-metal-rom')==j['native_binary_sha256']
assert sha(b/'bin/cara')==j['gl_binary_sha256']
for n,h in j['new_builds'].items():
 q=R/'build-prep'/n/'PROCESS.json';assert sha(q)==h and json.loads(q.read_text())['passed']
assert sha(j['actual_group_cpu_gate']['path'])==j['actual_group_cpu_gate']['sha256']
assert sha(R/'m1/composite-components-cpu-attempt-2/RESULT.json')==j['component_cpu_gate_sha256']
assert sha(R/'m1/joint-witness-reader-cpu-attempt-1/PROCESS.json')==j['witness_reader_cpu_sha256']
assert not(R/'m1/draw-display-composite-comparison-attempt-1').exists()
for n,h in j['prerequisite_gates'].items():
 q=R/n;assert sha(q)==h and json.loads(q.read_text())['passed']
owned.quiet()
release=H/'JOINT-COMPARISON-V5-RELEASE.json';assert not release.exists()
release.write_text(json.dumps({'released':True,'source_ready_sha256':sha(f),'peer_sha256':sha(peer),'native_runs_limit':6,'cases':['G1','O1','J1','J2','O2','G2'],'stop_first_failure':True,'performance_claim':False},indent=2)+'\n')
runpy.run_path(str(H/'run_joint_comparison_v5.py'),run_name='__main__')
