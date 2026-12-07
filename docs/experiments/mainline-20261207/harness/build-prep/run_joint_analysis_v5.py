from pathlib import Path
import sys,json,hashlib
H=Path(__file__).resolve().parent;R=H.parent;sys.path.insert(0,str(H));import owned
p=R/'runtime-prep/analyze_joint_comparison_v5.py';f=R/'runtime-prep/JOINT-COMPARISON-V5-SOURCE-READY.json'
sha=lambda p:hashlib.sha256(p.read_bytes()).hexdigest()
assert sha(f)=='62e0ef5573d360562d5e5ce9c803a7b64cccf0a81eb14064e2124eb20f245bc6'
j=json.loads(f.read_text());assert sha(p)==j['files'][p.name]
for n,h in j['files'].items():assert sha(R/'runtime-prep'/n)==h
assert json.loads((R/'m1/draw-display-composite-comparison-attempt-1/REPORT.json').read_text())['passed']
r=owned.run(['/Library/Developer/CommandLineTools/Library/Frameworks/Python3.framework/Versions/3.9/bin/python3.9','-I','-S','-B',str(p)],{'PATH':'/usr/bin:/bin:/usr/sbin:/sbin','HOME':str(Path.home()),'PYTHONDONTWRITEBYTECODE':'1'},R/'m1/joint-comparison-analysis-cpu-attempt-1',30)
assert r['passed'];print(json.dumps({'passed':True,'seconds':r['native_or_stage_launch_to_observed_reap_seconds']}))
