from pathlib import Path
import re,json,gzip,bisect,collections,hashlib
root=Path(__file__).resolve().parent
case=root/'R4'
receipt=json.loads((case/'RECEIPT.json').read_text());identity=json.loads((case/'SYMBOL-IDENTITY.json').read_text())
assert receipt['passed'] and identity['passed'] and identity['recorded_build_id_verified']
p=case/'offcpu-samples.txt';text=p.read_text()
assert 'lost_count: 0' in text and not re.search(r'lost_count: [1-9]',text)
sympath=Path('/Volumes/Fast/CaraBuild/cara-slide-main-profile-20261208/rgb8-symbols/native-symbols.txt.gz')
syms=gzip.decompress(sympath.read_bytes()).decode()
table=sorted((int(m[1],16),m[2]) for line in syms.splitlines() if (m:=re.match(r'^([0-9a-f]+) [tT] (.*)$',line)))
assert table;addresses=[a for a,_ in table]
def decode(a,name):
 i=bisect.bisect_right(addresses,int(a,16))-1
 assert i>=0
 return table[i][1]
result={}
for tid in [receipt['owner_tid'],receipt['pid']]:
 self=collections.Counter();dso=collections.Counter();cara=collections.Counter();api=collections.Counter();count=weight=0
 for body in re.split(r'(?m)^sample:\n',text)[1:]:
  body=re.split(r'(?m)^(?:context_switch|sample):',body)[0]
  if not re.search(r'^  event_type: cpu-clock$',body,re.M):continue
  match=re.search(r'^  thread_id: (\d+)$',body,re.M)
  if not match or int(match[1])!=tid:continue
  w=int(re.search(r'^  event_count: (\d+)$',body,re.M)[1]);assert w>0
  frames=[]
  for addr,file,name in re.findall(r'vaddr_in_file: ([0-9a-f]+)\n\s+file: (.*)\n\s+symbol: (.*)',body):
   if 'libmain.so' in file:name=decode(addr,name)
   frames.append((file,name))
  assert frames
  count+=1;weight+=w;self[frames[0][1]]+=w;dso[frames[0][0]]+=w
  first=next((name for file,name in frames if 'libmain.so' in file),'<no Cara frame>');cara[first]+=w
  for name in set(name for _,name in frames if re.fullmatch(r'gl[A-Z]\w*',name)):api[name]+=w
 def top(c):return [{'name':k,'sample_weight_percent':100*v/weight} for k,v in c.most_common(25)]
 assert count>0 and weight>0
 result[str(tid)]={'samples':count,'sample_weight_ns':weight,'self_dso':top(dso),'self_symbol':top(self),'first_cara_frame':top(cara),'inclusive_GL_API':top(api)}
out={'passed':True,'source_sha256':hashlib.sha256(p.read_bytes()).hexdigest(),'symbol_sha256':hashlib.sha256(sympath.read_bytes()).hexdigest(),'threads':result,'limits':'CPU-clock sampled context only. GL API contexts are inclusive and overlap. Nearest native text symbol names use the exact recorded binary symbol table, not source-line attribution. Diagnostic observers perturb timing; no GPU duration, exclusive API cost, or whole-run speedup.'}
(case/'CPU-SAMPLE-GATE.json').write_text(json.dumps(out,indent=2)+'\n')
print(json.dumps({k:{'samples':v['samples'],'first_cara_frame':v['first_cara_frame'][:10],'inclusive_GL_API':v['inclusive_GL_API'][:8],'self_dso':v['self_dso'][:4]} for k,v in result.items()},indent=2))
