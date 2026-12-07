from pathlib import Path
import sys,json,os
sys.dont_write_bytecode=True
HERE=Path(__file__).resolve().parent;sys.path.insert(0,str(HERE));import owned
build=Path('/Volumes/Fast/GPT/cara-m1-copy-boundary-20261207/build');env={'PATH':str(HERE/'tools/bin')+':/Volumes/Fast/Applications/Xcode.app/Contents/Developer/Toolchains/XcodeDefault.xctoolchain/usr/bin:/opt/homebrew/bin:/usr/bin:/bin:/usr/sbin:/sbin','HOME':str(Path.home()),'DEVELOPER_DIR':'/Volumes/Fast/Applications/Xcode.app/Contents/Developer','LANG':'C','LC_ALL':'C','PYTHONDONTWRITEBYTECODE':'1','TMPDIR':str(HERE)}
r=owned.run([str(HERE/'tools/bin/cmake'),'--build',str(build),'--target','cara','--parallel','4'],env,HERE/'gl-build-attempt-1',180)
print(json.dumps({'passed':r['passed'],'seconds':r['native_or_stage_launch_to_observed_reap_seconds']}))
