from pathlib import Path
import sys,os,json,hashlib
H=Path(__file__).resolve().parent;sys.path.insert(0,str(H));import owned
p=H.parent/'runtime-prep/recover_joint_retained_v5.py'
assert hashlib.sha256(p.read_bytes()).hexdigest()=='a36e123d2f19dd302b99b0b14e0b2fcbbc2e960d6a8fbd4d30c3a5227c27bd55'
peer=json.loads((H.parent/'runtime-prep/RETAINED-RECOVERY-V5-INDEPENDENT-REVIEW.json').read_text());assert peer['passed'] and peer['source_sha256']==hashlib.sha256(p.read_bytes()).hexdigest()
r=owned.run(['/Library/Developer/CommandLineTools/Library/Frameworks/Python3.framework/Versions/3.9/bin/python3.9','-I','-S','-B',str(p)],{'PATH':'/usr/bin:/bin:/usr/sbin:/sbin','HOME':str(Path.home()),'PYTHONDONTWRITEBYTECODE':'1'},H.parent/'m1/joint-retained-recovery-cpu-attempt-1',20)
assert r['passed'];print(json.dumps({'passed':True,'seconds':r['native_or_stage_launch_to_observed_reap_seconds']}))
