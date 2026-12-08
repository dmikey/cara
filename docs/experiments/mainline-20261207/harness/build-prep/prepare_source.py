from pathlib import Path
import json,hashlib,subprocess,sys,time
sys.dont_write_bytecode=True
HERE=Path(__file__).resolve().parent;sys.path.insert(0,str(HERE));import owned
R=HERE.parent;root=R.parents[1];recipe=json.loads((R/'recovery/M1-COMPOSITION-RECIPE.json').read_text());source=Path('/Volumes/Fast/GPT/cara-m1-copy-boundary-20261207/cara');base=Path(recipe['base_root']);peer=json.loads((R/'mali/M1-COMPOSITION-INDEPENDENT-SOURCE-REVIEW.json').read_text());assert peer['status']=='PASS_SOURCE_RECIPE_REVIEW_ONLY_NOT_BUILD_READY' and peer['source_ready_sha256']=='1155a97a936f605ac363e81ffdfe1b7ff7387a72fab5a21e3b9dc1bc6560e64a' and peer['recipe_sha256']=='0ed6ed383ea86d1affb2921e067b41d9ecb9f8f10ece7e0071b717cf81bc4212'
sha=lambda p:hashlib.sha256(Path(p).read_bytes()).hexdigest()
def git(p,*args):
 owned.quiet();return subprocess.check_output(['/usr/bin/git','-c','core.hooksPath=/dev/null','-c','commit.gpgsign=false','-C',str(p),*args],text=True,timeout=40).strip()
assert not source.exists();assert git(base,'rev-parse','HEAD')==recipe['base_commit'];assert git(base,'status','--porcelain')==''
source.parent.mkdir(parents=True,exist_ok=True);git(base,'worktree','add','--detach',str(source),recipe['base_commit']);before=git(source,'rev-parse','HEAD')
last=[0.]
def pulse():
 if time.monotonic()-last[0]>.5:owned.quiet();last[0]=time.monotonic()
for rel,item in recipe['overrides'].items():
 p=Path(item['path']);assert sha(p)==item['sha256'];q=source/rel;q.parent.mkdir(parents=True,exist_ok=True);q.write_bytes(p.read_bytes());assert sha(q)==item['sha256'];pulse()
git(source,'add','--',*recipe['overrides']);git(source,'-c','user.name=Cara private performance','-c','user.email=cara-private@localhost','commit','-m','Restore exact retained M1 performance files on new public baseline');functional=git(source,'rev-parse','HEAD');assert git(source,'status','--porcelain')==''
probe=R/'m1/copy-boundary-census-source-v6';ready=json.loads((probe/'SOURCE-READY.json').read_text());assert sha(probe/'SOURCE-READY.json')=='709d7feeeee23297fd16c047960479d9bffb7bd76ac47ae9acd62bd9c319ac23';overlay={}
for p in sorted((probe/'overlay').rglob('*')):
 if p.is_file():
  rel=str(p.relative_to(probe/'overlay'));assert sha(p)==ready['files']['overlay/'+rel];q=source/rel;q.parent.mkdir(parents=True,exist_ok=True);q.write_bytes(p.read_bytes());overlay[rel]=sha(q);pulse()
git(source,'add','--',*overlay);git(source,'-c','user.name=Cara private performance','-c','user.email=cara-private@localhost','commit','-m','Privately observe Metal publication caller and dependency boundaries');revision=git(source,'rev-parse','HEAD');assert git(source,'status','--porcelain')==''
files={}
for rel in git(source,'ls-files').splitlines():
 p=source/rel
 if p.is_file():files[rel]=sha(p);pulse()
j={'source':str(source),'base':before,'functional_revision':functional,'revision':revision,'recipe_sha256':sha(R/'recovery/M1-COMPOSITION-RECIPE.json'),'probe_source_ready_sha256':sha(probe/'SOURCE-READY.json'),'overlay':overlay,'source_files':files,'whole_historical_ff03_restored':False,'scope':'New private recovery baseline; no build/runtime/promotion yet; natural configure fingerprint required.'};(HERE/'PREPARED-SOURCE.json').write_text(json.dumps(j,indent=2)+'\n');owned.quiet();print(json.dumps({k:j[k] for k in ['source','functional_revision','revision']}))
