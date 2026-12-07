from pathlib import Path
import os,sys,json,hashlib,time
sys.dont_write_bytecode=True
HERE=Path(__file__).resolve().parent;sys.path.insert(0,str(HERE));import owned
r=json.loads((HERE/'PREPARED-SOURCE.json').read_text());source=Path(r['source']);out=HERE/'build-attempt-1';assert not out.exists()
last=[0.]
def pulse():
 if time.monotonic()-last[0]>=.5:owned.quiet();last[0]=time.monotonic()
for rel,h in r['source_files'].items():
 assert hashlib.sha256((source/rel).read_bytes()).hexdigest()==h,rel;pulse()
owned.quiet();env={'PATH':str(HERE/'tools/bin')+':/Volumes/Fast/Applications/Xcode.app/Contents/Developer/Toolchains/XcodeDefault.xctoolchain/usr/bin:/opt/homebrew/bin:/usr/bin:/bin:/usr/sbin:/sbin','HOME':str(Path.home()),'DEVELOPER_DIR':'/Volumes/Fast/Applications/Xcode.app/Contents/Developer','LANG':'C','LC_ALL':'C','PYTHONDONTWRITEBYTECODE':'1','TMPDIR':str(HERE)}
argv=['/Library/Developer/CommandLineTools/Library/Frameworks/Python3.framework/Versions/3.9/bin/python3.9','-B',str(source/'tools/build_native_metal.py'),'mac','--build-dir','/Volumes/Fast/GPT/cara-m1-copy-boundary-20261207/build','--cpu-jit','--prefix-path','/opt/homebrew','--jobs','4']
try:receipt=owned.run(argv,env,out,600)
except BaseException:
 print('Build stopped; preserve '+str(out),flush=True);raise
print(json.dumps({'passed':receipt['passed'],'build':'/Volumes/Fast/GPT/cara-m1-copy-boundary-20261207/build','seconds':receipt['native_or_stage_launch_to_observed_reap_seconds']}))
