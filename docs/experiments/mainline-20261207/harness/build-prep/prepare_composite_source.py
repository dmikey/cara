from pathlib import Path
import sys,json,hashlib,shutil,subprocess
H=Path(__file__).resolve().parent;R=H.parent;sys.path.insert(0,str(H));import owned
sha=lambda x:hashlib.sha256(x.read_bytes()).hexdigest();p=R/'m1/draw-display-composite-source-v3';s=Path('/Volumes/Fast/GPT/cara-m1-copy-boundary-20261207/cara');b=s.parent/'build';owned.quiet()
assert not subprocess.check_output(['git','-C',str(s),'status','--porcelain'])
draft=p/'SOURCE-DRAFT.json';j=json.loads(draft.read_text())
for n,h in j['files'].items():assert sha(p/n)==h
peers=[p/'SECOND-INDEPENDENT-SOURCE-REVIEW-V3.json',R/'mali/DRAW-DISPLAY-COMPOSITE-V3-INDEPENDENT-SOURCE-REVIEW.json']
for peer in peers:
 q=json.loads(peer.read_text());assert q['passed'] and q['source_draft_sha256']==sha(draft)
assert json.loads((R/'m1/composite-components-cpu-attempt-2/RESULT.json').read_text())['passed']
files=[n[8:] for n in j['files'] if n.startswith('overlay/')];assert len(files)==7
for n in files:assert sha(s/n)==j['files']['original/'+n]
archive=s.parent/'geometry-products';archive.mkdir();saved={}
for name in ['bin/cara-metal-rom.app','bin/cara','native-metal-audit.json','native-metal-compiler-policy.json','native-metal-configure.json','build.ninja','CMakeCache.txt','src/core/cara_state_version.h']:
 src=b/name;dst=archive/name;dst.parent.mkdir(parents=True,exist_ok=True)
 if src.is_dir():shutil.copytree(src,dst)
 else:shutil.copy2(src,dst)
for x in archive.rglob('*'):
 if x.is_file():saved[str(x.relative_to(archive))]=sha(x)
(H/'GEOMETRY-PRODUCT-COPY.json').write_text(json.dumps({'directory':str(archive),'files':saved},indent=2)+'\n')
ready={'files':j['files'],'source_draft_sha256':sha(draft),'peers':{str(x):sha(x) for x in peers},'component_cpu_result_sha256':sha(R/'m1/composite-components-cpu-attempt-2/RESULT.json'),'build_only':True,'native_release_absent':True,'actual_group_negative_gate_pending':True,'default_off':True};(p/'SOURCE-READY.json').write_text(json.dumps(ready,indent=2)+'\n')
for n in files:shutil.copy2(p/'overlay'/n,s/n)
subprocess.run(['git','-C',str(s),'add']+files,check=True);subprocess.run(['git','-C',str(s),'commit','-m','Stage private checked draw RGB565 display composite'],check=True)
rev=subprocess.check_output(['git','-C',str(s),'rev-parse','HEAD'],text=True).strip();(H/'COMPOSITE-PREPARED.json').write_text(json.dumps({'revision':rev,'changed_files':files,'source_ready_sha256':sha(p/'SOURCE-READY.json'),'runtime_release':False},indent=2)+'\n')
f=(H/'run_geometry_build.py').read_text().replace('GEOMETRY-PREPARED.json','COMPOSITE-PREPARED.json').replace('m1/draw-display-geometry-source-v1','m1/draw-display-composite-source-v3').replace('geometry-build-attempt-1','composite-build-attempt-1').replace('geometry-gl-build-attempt-1','composite-gl-build-attempt-1');(H/'run_composite_build.py').write_text(f)
print(rev)
