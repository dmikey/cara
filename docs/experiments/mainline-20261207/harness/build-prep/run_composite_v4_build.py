from pathlib import Path
import sys,json,hashlib,subprocess
sys.dont_write_bytecode=True
HERE=Path(__file__).resolve().parent;R=HERE.parent;sys.path.insert(0,str(HERE));import owned
s=Path('/Volumes/Fast/GPT/cara-m1-copy-boundary-20261207/cara');b=s.parent/'build';j=json.loads((HERE/'COMPOSITE-V4-PREPARED.json').read_text());assert j['revision']==subprocess.check_output(['/usr/bin/git','-C',str(s),'rev-parse','HEAD'],text=True).strip()
cp=R/'m1/draw-display-composite-source-v4';ready=json.loads((cp/'SOURCE-READY.json').read_text())
for n in j['changed_files']:assert hashlib.sha256((s/n).read_bytes()).hexdigest()==ready['files']['overlay/'+n]
env={'PATH':str(HERE/'tools/bin')+':/Volumes/Fast/Applications/Xcode.app/Contents/Developer/Toolchains/XcodeDefault.xctoolchain/usr/bin:/opt/homebrew/bin:/usr/bin:/bin:/usr/sbin:/sbin','HOME':str(Path.home()),'DEVELOPER_DIR':'/Volumes/Fast/Applications/Xcode.app/Contents/Developer','LANG':'C','LC_ALL':'C','PYTHONDONTWRITEBYTECODE':'1','TMPDIR':str(HERE)}
py='/Library/Developer/CommandLineTools/Library/Frameworks/Python3.framework/Versions/3.9/bin/python3.9'
r=owned.run([py,'-B',str(s/'tools/build_native_metal.py'),'mac','--build-dir',str(b),'--shader-sources',str(b/'shader-sources'),'--cpu-jit','--prefix-path','/opt/homebrew','--jobs','4'],env,HERE/'composite-v4-build-attempt-1',180)
assert r['passed'];g=owned.run([str(HERE/'tools/bin/cmake'),'--build',str(b),'--target','cara','--parallel','4'],env,HERE/'composite-v4-gl-build-attempt-1',60);assert g['passed'];print(json.dumps({'passed':True,'metal_seconds':r['native_or_stage_launch_to_observed_reap_seconds'],'gl_seconds':g['native_or_stage_launch_to_observed_reap_seconds']}))
