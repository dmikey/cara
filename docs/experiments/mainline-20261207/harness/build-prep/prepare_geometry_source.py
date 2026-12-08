from pathlib import Path
import json,hashlib,shutil,subprocess
HERE=Path(__file__).resolve().parent;R=HERE.parent;s=Path('/Volumes/Fast/GPT/cara-m1-copy-boundary-20261207/cara');b=s.parent/'build';p=R/'m1/draw-display-geometry-source-v1';sha=lambda x:hashlib.sha256(x.read_bytes()).hexdigest()
assert not subprocess.check_output(['git','-C',str(s),'status','--porcelain']);peer=json.loads((p/'INDEPENDENT-REVIEW.json').read_text());assert peer['passed']
j=json.loads((p/'SOURCE-READY.json').read_text())
for n,h in j['files'].items():assert sha(p/n)==h
n='emulator/src/video_core/renderer_metal/pica_metal_native_draw_lane.mm';assert sha(s/n)==j['files']['original/'+n]
d=s.parent/'upload-products';d.mkdir();files={}
for name in ['bin/cara-metal-rom.app','bin/cara','native-metal-audit.json','native-metal-compiler-policy.json','native-metal-configure.json','build.ninja','CMakeCache.txt','src/core/cara_state_version.h']:
 src=b/name;dst=d/name;dst.parent.mkdir(parents=True,exist_ok=True)
 if src.is_dir():shutil.copytree(src,dst)
 else:shutil.copy2(src,dst)
for x in d.rglob('*'):
 if x.is_file():files[str(x.relative_to(d))]=sha(x)
(HERE/'UPLOAD-PRODUCT-COPY.json').write_text(json.dumps({'directory':str(d),'files':files},indent=2)+'\n')
shutil.copy2(p/'overlay'/n,s/n)
subprocess.run(['git','-C',str(s),'add',n],check=True);subprocess.run(['git','-C',str(s),'commit','-m','Add bounded private draw-display geometry diagnostic'],check=True)
rev=subprocess.check_output(['git','-C',str(s),'rev-parse','HEAD'],text=True).strip()
(HERE/'GEOMETRY-PREPARED.json').write_text(json.dumps({'revision':rev,'changed_files':[n]},indent=2)+'\n')
f=(HERE/'run_upload_build.py').read_text().replace('UPLOAD-WITNESS-PREPARED.json','GEOMETRY-PREPARED.json').replace('m1/untracked-upload-mode-witness-source-v1','m1/draw-display-geometry-source-v1').replace('upload-build-attempt-1','geometry-build-attempt-1').replace('upload-gl-build-attempt-1','geometry-gl-build-attempt-1');(HERE/'run_geometry_build.py').write_text(f)
runtime=R/'runtime-prep/run_display_geometry.py';v=runtime.read_text();assert v.count('GEOMETRY_REVISION_BIND_BEFORE_RELEASE')==1;runtime.write_text(v.replace('GEOMETRY_REVISION_BIND_BEFORE_RELEASE',rev))
print(rev)
