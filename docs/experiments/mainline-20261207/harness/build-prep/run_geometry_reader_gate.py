from pathlib import Path
import json,sys,hashlib
HERE=Path(__file__).resolve().parent;R=HERE.parent;sys.path.insert(0,str(HERE));import owned
p=R/'runtime-prep';sha=lambda q:hashlib.sha256(q.read_bytes()).hexdigest();ready=json.loads((p/'GEOMETRY-READER-SOURCE.json').read_text())
for n,h in ready['files'].items():assert sha(p/n)==h
peer=json.loads((p/'GEOMETRY-READER-INDEPENDENT-REVIEW.json').read_text());assert peer['passed'] and peer['source_ready_sha256']==sha(p/'GEOMETRY-READER-SOURCE.json')
env={'PATH':'/usr/bin:/bin:/usr/sbin:/sbin','HOME':str(Path.home()),'LANG':'C','LC_ALL':'C','TMPDIR':str(HERE),'PYTHONDONTWRITEBYTECODE':'1'}
py='/Library/Developer/CommandLineTools/Library/Frameworks/Python3.framework/Versions/3.9/bin/python3.9'
r=owned.run([py,'-I','-S','-B',str(p/'test_display_geometry.py')],env,R/'m1/draw-display-geometry-reader-attempt-1',15);assert r['passed'];print(json.dumps({'passed':True,'seconds':r['native_or_stage_launch_to_observed_reap_seconds']}))
