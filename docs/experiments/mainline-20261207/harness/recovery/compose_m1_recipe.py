import pathlib,json,hashlib,re,posixpath
R=pathlib.Path(__file__).resolve().parent; W=R.parents[2]
base=R/'official-source'; dec2=R/'dec2-candidate-fragments'; ff=W/'outputs/cara-parallel-resume-20261207/m1/ff03-retained-reconstruction/source'
def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()
def local(p):return p.exists() and not(p.stat().st_flags&0x40000000)
# Ordered full-file layers only; no source tree is written.
overrides={}; layers=[]; unavailable=[]
def add(rel,p,expected,provenance,confidence):
 p=pathlib.Path(p); state='LOCAL_EXACT' if local(p) and sha(p)==expected else ('OFFLOADED' if p.exists() else 'MISSING')
 if local(p) and state!='LOCAL_EXACT':raise RuntimeError('Hash mismatch '+str(p))
 entry={'path':str(p),'sha256':expected,'state':state,'provenance':str(provenance),'version_claim':confidence}
 overrides[rel]=entry
 if state!='LOCAL_EXACT':unavailable.append({'relative_path':rel,**entry})
proof=json.loads((R/'DEC2-CANDIDATE-RECONSTRUCTION.json').read_text())
# The independently reconstructed files already have exact retained manifest proofs.
actual_dec2={str(p.relative_to(dec2)) for p in dec2.rglob('*') if p.is_file()}
if actual_dec2!=set(proof['files']):raise RuntimeError('Dec2 exact file-set mismatch')
if sha(pathlib.Path(proof['manifest_path']))!=proof['manifest_sha256']:raise RuntimeError('Dec2 retained manifest mismatch')
for rel,v in sorted(proof['files'].items()):
 p=dec2/rel
 if p.stat().st_size!=v['expected']['bytes']:raise RuntimeError('Dec2 file size mismatch '+rel)
 add(rel,p,v['expected']['sha256'],R/'DEC2-CANDIDATE-RECONSTRUCTION.json','EXACT_TESTED_DEC2_9b439_FILE_NOT_FULL_FF03')
layers.append({'name':'exact_dec2_candidate','paths':len(overrides)})
for day,folder in [('20261202','m1-padding-preserving-source'),('20261203','padding-status-reuse-source'),('20261203','api-boundary-observer-source'),('20261204','display-crop-input-pool-source-v2'),('20261204','uniform-destination-fill-source-v4')]:
 d=W/('outputs/cara-parallel-resume-'+day+('/' if day=='20261202' else '/m1/')+folder); rp=d/'SOURCE-READY.json';j=json.loads(rp.read_text()); dic=j.get('overlay_files',j.get('files',j.get('source_files',{}))); count=0
 for n,v in dic.items():
  if 'emulator/' not in n:continue
  if n.startswith('/') or n.startswith('outputs/'):p=pathlib.Path(n)
  elif n.startswith('overlay/'):p=d/n
  else:p=d/'overlay'/n
  rel='emulator/'+n.split('emulator/',1)[1]
  add(rel,p,v,rp,'EXACT_RETAINED_LAYER_FULL_FILE_NOT_FULL_FF03');count+=1
 layers.append({'name':folder,'source_ready':str(rp),'source_ready_sha256':sha(rp),'paths':count})
inv=ff.parent/'INVERSE-PROOF.json';j=json.loads(inv.read_text())
for rel,v in j['files'].items():add(rel,ff/rel,v['sha256'],inv,'EXACT_FF03_FILE_INVERSE_RETAINED_REVIEWED_DIFF')
layers.append({'name':'inverse_ff03_files','proof':str(inv),'proof_sha256':sha(inv),'paths':len(j['files'])})
# Header/source graph rooted in all 14 reviewed census source files, excluding the new census header for the functional baseline.
v7=W/'outputs/cara-parallel-resume-20261206/m1/command-census-source-v7/SOURCE-READY.json'; vj=json.loads(v7.read_text()); roots=['emulator/'+n.split('/overlay/emulator/',1)[1] for n in vj['files'] if '/overlay/emulator/' in n]
def resolve(rel):
 if rel in overrides:return overrides[rel]
 p=base/rel
 if p.is_file():return {'path':str(p),'sha256':sha(p) if local(p) else None,'state':'LOCAL_BASE' if local(p) else 'OFFLOADED','provenance':'official292','version_claim':'PUBLIC292_NO_PROOF_UNCHANGED_THROUGH_FF03'}
 return None
queue=[x for x in roots if not x.endswith('pica_metal_command_census.h')]; seen={}; edges=[]; missing=[]
while queue:
 rel=queue.pop(0)
 if rel in seen:continue
 info=resolve(rel)
 if not info:missing.append({'relative_path':rel,'reason':'No full snapshot or official file'});continue
 seen[rel]=info
 p=pathlib.Path(info['path'])
 if not local(p):continue
 content=p.read_text(errors='replace')
 for inc in re.findall(r'^\s*#include\s*"([^"\n]+)"',content,re.M):
  choices=[posixpath.normpath(str(pathlib.PurePosixPath(rel).parent/inc)),posixpath.normpath('emulator/src/'+inc)]
  target=next((c for c in choices if c.startswith('emulator/') and (c in overrides or (base/c).is_file())),None)
  edges.append({'from':rel,'include':inc,'resolved':target})
  if target and ('/renderer_metal/' in target or '/cara/native_mac/' in target):queue.append(target)
  elif target is None:missing.append({'from':rel,'include':inc,'reason':'Optional private catalog asset under CARA_PRIVATE_GATE_METAL_CATALOG; not required when unset' if inc=='pica_metal_gate_catalog_data.inc' else 'Unresolved quoted include','conditional':inc=='pica_metal_gate_catalog_data.inc'})
 # Include counterpart implementation units for selected Metal headers.
 if '/renderer_metal/' in rel and pathlib.PurePosixPath(rel).suffix in ['.h','.hh']:
  stem=str(pathlib.PurePosixPath(rel).with_suffix(''))
  for suffix in ['.cpp','.mm']:
   target=stem+suffix
   if target in overrides or (base/target).is_file():queue.append(target)
report={'status':'SOURCE_RECIPE_ONLY_NOT_FULL_FF03_RESTORATION_NOT_COMPILE_PROOF','base_commit':'292147c7b957c5cdfd3f7e4aa3e0dda017296b98','base_root':str(base),'layers':layers,'overrides':overrides,'v7_roots':roots,'resolved_dependency_files':seen,'include_edges':edges,'missing_or_unresolved':missing,'unavailable_selected':[{'relative_path':rel,**entry} for rel,entry in overrides.items() if entry['state']!='LOCAL_EXACT'],'superseded_unavailable_layers':unavailable,'constraints':['No rejected raw-borrow or row-gather overlay adopted','CARA_PRIVATE_GATE_METAL_CATALOG must remain unset unless separately recovered exact assets are supplied','No source tree mutation, configure, compiler, fixture, native, app or device execution','No whole historical ff03/C8 equality claim without complete manifest','New recovered baseline requires its own normal fingerprint and correctness/performance validation before promotion']}
(R/'M1-COMPOSITION-RECIPE.json').write_text(json.dumps(report,indent=2)+'\n')
print(json.dumps({'layers':len(layers),'overrides':len(overrides),'dependencies':len(seen),'unavailable':[{'relative_path':rel,**entry} for rel,entry in overrides.items() if entry['state']!='LOCAL_EXACT'],'missing':missing},indent=2))
