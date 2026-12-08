from pathlib import Path
import sys,json,hashlib
H=Path(__file__).resolve().parent;R=H.parent;p=R/'runtime-prep';sys.path.insert(0,str(H));import owned
sha=lambda x:hashlib.sha256(x.read_bytes()).hexdigest();j=json.loads((p/'JOINT-READER-SOURCE.json').read_text())
for n,h in j['files'].items():assert sha(p/n)==h
peer=json.loads((p/'JOINT-READER-INDEPENDENT-REVIEW.json').read_text());assert peer['passed'] and peer['source_ready_sha256']==sha(p/'JOINT-READER-SOURCE.json')
env={'PATH':'/usr/bin:/bin:/usr/sbin:/sbin','HOME':str(Path.home()),'LANG':'C','LC_ALL':'C','TMPDIR':str(H),'PYTHONDONTWRITEBYTECODE':'1'}
py='/Library/Developer/CommandLineTools/Library/Frameworks/Python3.framework/Versions/3.9/bin/python3.9'
r=owned.run([py,'-I','-S','-B',str(p/'test_joint_display.py')],env,R/'m1/joint-witness-reader-cpu-attempt-1',15);assert r['passed'];print(json.dumps({'passed':True,'seconds':r['native_or_stage_launch_to_observed_reap_seconds']}))
