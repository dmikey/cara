"""New CPU component gates only: no Metal device, emulator, draw or timing claim."""
from pathlib import Path
import sys,json,hashlib
H=Path(__file__).resolve().parent;R=H.parent;sys.path.insert(0,str(H));import owned
sha=lambda p:hashlib.sha256(p.read_bytes()).hexdigest()
packets=[R/'m1/display-rgb565-fusion-source-v2',R/'m1/draw-display-exact-plan-source-v2']
for p in packets:
 j=json.loads((p/'SOURCE-READY.json').read_text());peer=json.loads((p/'INDEPENDENT-REVIEW.json').read_text());assert peer['passed'] and peer['source_ready_sha256']==sha(p/'SOURCE-READY.json')
 for n,h in j['files'].items():assert sha(p/n)==h
out=R/'m1/composite-components-cpu-attempt-2';assert not out.exists();out.mkdir();stages=[];failure=None
py='/Library/Developer/CommandLineTools/Library/Frameworks/Python3.framework/Versions/3.9/bin/python3.9'
compiler='/Volumes/Fast/Applications/Xcode.app/Contents/Developer/Toolchains/XcodeDefault.xctoolchain/usr/bin/clang++'
sdk='/Volumes/Fast/Applications/Xcode.app/Contents/Developer/Platforms/MacOSX.platform/Developer/SDKs/MacOSX.sdk'
env={'PATH':'/usr/bin:/bin:/usr/sbin:/sbin','HOME':str(Path.home()),'LANG':'C','LC_ALL':'C','TMPDIR':str(H),'DEVELOPER_DIR':'/Volumes/Fast/Applications/Xcode.app/Contents/Developer','PYTHONDONTWRITEBYTECODE':'1'}
ready={'packets':{str(p):sha(p/'SOURCE-READY.json') for p in packets},'compiler':compiler,'sdk':sdk,'scope':'New CPU/SYNTHETIC oracle plus pure planner and retained SHAPE assumptions only, not GPU/native admission/error proof; do not repeat passed stages.'};(out/'READY.json').write_text(json.dumps(ready,indent=2)+'\n')
try:
 module_wrapper='import sys,runpy;sys.path.insert(0,'+repr(str(packets[0]))+');runpy.run_path('+repr(str(packets[0]/'test_cpu_oracle.py'))+',run_name="__main__")'
 stages.append(owned.run([py,'-I','-S','-B','-c',module_wrapper],env,out/'kernel-oracle',30))
 for label,filename in [('synthetic','synthetic_tests.cpp'),('retained-shapes','retained_shape_tests.cpp')]:
  exe=out/label
  stages.append(owned.run([compiler,'-std=c++20','-O2','-Wall','-Wextra','-pedantic','-isysroot',sdk,'-I',str(packets[1]),str(packets[1]/filename),'-o',str(exe)],env,out/('compile-'+label),30))
  stages.append(owned.run([str(exe)],env,out/('run-'+label),15))
except BaseException as e:failure=repr(e);raise
finally:
 (out/'RESULT.json').write_text(json.dumps({'passed':failure is None and len(stages)==5,'failure':failure,'completed_stages':stages,'scope':ready['scope']},indent=2)+'\n')
print(json.dumps({'passed':True,'stages':len(stages),'seconds':[x['native_or_stage_launch_to_observed_reap_seconds'] for x in stages]}))
