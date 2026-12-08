from pathlib import Path
import json,hashlib,shutil,subprocess,sys
H=Path(__file__).resolve().parent;R=H.parent;sys.path.insert(0,str(H));import owned
sha=lambda x:hashlib.sha256(x.read_bytes()).hexdigest();s=Path('/Volumes/Fast/GPT/cara-m1-copy-boundary-20261207/cara');b=s.parent/'build';p=R/'m1/draw-display-composite-source-v5';prior=R/'m1/draw-display-composite-source-v4';owned.quiet();assert not subprocess.check_output(['git','-C',str(s),'status','--porcelain'])
draft=p/'SOURCE-DRAFT.json';j=json.loads(draft.read_text());peer=p/'V5-NATIVE-GRAPH-INDEPENDENT-REVIEW.json';v=json.loads(peer.read_text());assert v['passed'] and v['source_draft_sha256']==sha(draft)
for n,h in j['files'].items():assert sha(p/n)==h
files=[n[8:] for n in j['files'] if n.startswith('overlay/')];assert len(files)==7
for n in files:assert sha(s/n)==sha(prior/'overlay'/n)
assert json.loads((R/'m1/sealed-draw-prefix-cpu-attempt-2/RESULT.json').read_text())['passed']
assert json.loads((R/'m1/composite-components-cpu-attempt-2/RESULT.json').read_text())['passed']
assert json.loads((R/'m1/joint-witness-reader-cpu-attempt-1/PROCESS.json').read_text())['passed']
archive=s.parent/'composite-pre-native-graph-products';archive.mkdir();saved={}
for name in ['bin/cara-metal-rom.app','bin/cara','native-metal-audit.json','native-metal-compiler-policy.json','native-metal-configure.json','build.ninja','CMakeCache.txt','src/core/cara_state_version.h']:
 src=b/name;dst=archive/name;dst.parent.mkdir(parents=True,exist_ok=True)
 if src.is_dir():shutil.copytree(src,dst)
 else:shutil.copy2(src,dst)
for f in archive.rglob('*'):
 if f.is_file():saved[str(f.relative_to(archive))]=sha(f)
(H/'COMPOSITE-PRE-NATIVE-GRAPH-PRODUCT-COPY.json').write_text(json.dumps({'directory':str(archive),'files':saved},indent=2)+'\n')
(p/'SOURCE-READY.json').write_text(json.dumps({'files':j['files'],'source_draft_sha256':sha(draft),'peer_sha256':sha(peer),'build_only':True,'functional_base_source_ready_sha256':sha(prior/'SOURCE-READY.json'),'actual_group_cpu_pass_sha256':sha(R/'m1/sealed-draw-prefix-cpu-attempt-2/RESULT.json'),'runtime_release_absent':True,'new_cpu_algorithms':False,'quiet_decline_observer':False},indent=2)+'\n')
n='emulator/src/video_core/renderer_metal/pica_metal_native_draw_lane.mm';shutil.copy2(p/'overlay'/n,s/n);subprocess.run(['git','-C',str(s),'add',n],check=True);subprocess.run(['git','-C',str(s),'commit','-m','Guard native dependency closure before private joint display'],check=True);rev=subprocess.check_output(['git','-C',str(s),'rev-parse','HEAD'],text=True).strip()
(H/'COMPOSITE-V5-PREPARED.json').write_text(json.dumps({'revision':rev,'changed_files':[n],'source_ready_sha256':sha(p/'SOURCE-READY.json'),'runtime_release':False},indent=2)+'\n')
f=(H/'run_composite_build.py').read_text().replace('COMPOSITE-PREPARED.json','COMPOSITE-V5-PREPARED.json').replace('m1/draw-display-composite-source-v3','m1/draw-display-composite-source-v5').replace('composite-build-attempt-1','composite-v5-build-attempt-1').replace('composite-gl-build-attempt-1','composite-v5-gl-build-attempt-1');(H/'run_composite_v5_build.py').write_text(f);print(rev)
