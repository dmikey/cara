"""Postexit CPU/scheduler analysis. Crosscheck raw perf dump and symbolized text."""
from pathlib import Path
import pathlib
import re,json,gzip,struct,bisect,collections,hashlib,sys,importlib.util
root=pathlib.Path('/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-slide-canonical-cpu-guarded-20261211')
case=root/sys.argv[1];symbols=Path(sys.argv[2])
r=json.loads((case/'RECEIPT.json').read_text());identity=json.loads((case/'SYMBOL-IDENTITY.json').read_text())
assert r['passed'] and r['native_thread_returned'] and not r.get('cleanup_error')
assert identity['passed'] and identity['recorded_build_id_verified']
elf=(symbols/'libmain.so').read_bytes();assert hashlib.sha256(elf).hexdigest()==identity['unstripped_sha256']
assert elf[:6]==b'\x7fELF\x02\x01'
nm=gzip.decompress((symbols/'native-symbols.txt.gz').read_bytes()).decode();labels={}
for line in nm.splitlines():
 if m:=re.match(r'^([0-9a-f]+) [tTwW] (.*)$',line):labels.setdefault(int(m[1],16),m[2])
shoff=struct.unpack_from('<Q',elf,40)[0];entry,count=struct.unpack_from('<HH',elf,58);assert entry==64
sections=[struct.unpack_from('<IIQQQQIIQQ',elf,shoff+i*64) for i in range(count)]
functions=[]
for sec in sections:
 if sec[1]!=2:continue
 offset,size,link,stride=sec[4],sec[5],sec[6],sec[9];assert stride==24 and size%24==0 and offset+size<=len(elf)
 stringsec=sections[link];strings=elf[stringsec[4]:stringsec[4]+stringsec[5]]
 for pos in range(offset,offset+size,24):
  name,info,_,shndx,addr,length=struct.unpack_from('<IBBHQQ',elf,pos)
  if info&15!=2 or not length or not shndx:continue
  end=strings.find(b'\x00',name);assert end>=name
  functions.append((addr,length,labels.get(addr,strings[name:end].decode())))
functions.sort();addresses=[a for a,_,_ in functions]
def decode(address):
 addr=int(address,16);i=bisect.bisect_right(addresses,addr)-1
 while i>=0:
  start,size,name=functions[i]
  if start<=addr<start+size:return name
  if i==0 or functions[i-1][0]!=start:break
  i-=1
 return '<outside sized native function>'
text=(case/'offcpu-samples.txt').read_text();dump=(case/'offcpu-dump.txt').read_text()
assert 'lost_count: 0' in text and not re.search(r'lost_count: [1-9]',text)
attrs=dump.split('attr 1:',1)[1].split('attr 2:',1)[0]
ids=set(map(int,re.search(r'^  ids: (.+)$',attrs,re.M)[1].split()));assert ids
raw={}
for part in re.split(r'(?m)^record sample:',dump)[1:]:
 body=re.split(r'(?m)^record ',part)[0]
 event=int(re.search(r'^  id (\d+)$',body,re.M)[1])
 if event not in ids:continue
 pid,tid=map(int,re.search(r'^  pid (\d+), tid (\d+)$',body,re.M).groups());assert pid==r['pid']
 t=int(re.search(r'^  time (\d+)$',body,re.M)[1]);cpu=int(re.search(r'^  cpu (\d+),',body,re.M)[1]);period=int(re.search(r'^  period (\d+)$',body,re.M)[1])
 assert (tid,t) not in raw and 0<=cpu<8 and period>0;raw[tid,t]=(cpu,period)
threads={};observed={};names={}
for part in re.split(r'(?m)^sample:\n',text)[1:]:
 body=re.split(r'(?m)^(?:context_switch|sample):',part)[0]
 tid=int(re.search(r'^  thread_id: (\d+)$',body,re.M)[1]);names[tid]=re.search(r'^  thread_name: (.+)$',body,re.M)[1]
 if not re.search(r'^  event_type: cpu-clock$',body,re.M):continue
 t=int(re.search(r'^  time: (\d+)$',body,re.M)[1]);weight=int(re.search(r'^  event_count: (\d+)$',body,re.M)[1]);assert (tid,t) in raw
 cpu,period=raw[tid,t];assert period==weight and (tid,t) not in observed;observed[tid,t]=weight
 frames=[]
 for addr,file,name in re.findall(r'vaddr_in_file: ([0-9a-f]+)\n\s+file: (.*)\n\s+symbol: (.*)',body):
  if 'libmain.so' in file:name=decode(addr)
  frames.append({'address':addr,'file':file,'symbol':name})
 assert frames
 d=threads.setdefault(tid,{'samples':0,'weight':0,'cpus':collections.Counter(),'self_dso':collections.Counter(),'self_symbol':collections.Counter(),'first_native':collections.Counter(),'GL':collections.Counter()})
 d['samples']+=1;d['weight']+=weight;d['cpus'][cpu]+=weight;d['self_dso'][frames[0]['file']]+=weight;d['self_symbol'][frames[0]['symbol']]+=weight
 d['first_native'][next((x['symbol'] for x in frames if 'libmain.so' in x['file']),'<no native frame>')]+=weight
 for api in set(x['symbol'] for x in frames if re.fullmatch(r'gl[A-Z]\w*',x['symbol'])):d['GL'][api]+=weight
assert set(observed)==set(raw),'raw/text CPU samples differ'
total=sum(x['weight'] for x in threads.values());assert total>0
cpu=[]
for tid,d in sorted(threads.items(),key=lambda item:item[1]['weight'],reverse=True):
 row={'tid':tid,'thread':names[tid],'samples':d['samples'],'estimated_sample_cpu_ms':d['weight']/1e6,'share_of_captured_CPU_percent':100*d['weight']/total,'cpu_ids_percent':{str(k):100*v/d['weight'] for k,v in sorted(d['cpus'].items())}}
 for label in ['self_dso','self_symbol','first_native','GL']:row[label]=[{'name':k,'percent_of_thread_samples':100*v/d['weight']} for k,v in d[label].most_common(12)]
 cpu.append(row)
spec=importlib.util.spec_from_file_location('frozen_offcpu',Path('/Volumes/Fast/GPT/cara-slide-gadd-state-cost-20261208/cara/docs/rg-slide-mali-handoff/summarize-boundary-offcpu.py'));mod=importlib.util.module_from_spec(spec);spec.loader.exec_module(mod)
joined=mod.analyze(text,nm,r['owner_tid'],r['pid']);off={}
for span in joined['spans']:
 tid=span['tid'];d=off.setdefault(tid,{'count':0,'ns':0,'max_ns':0,'first_native':collections.Counter(),'GL':collections.Counter()})
 d['count']+=1;d['ns']+=span['off_ns'];d['max_ns']=max(d['max_ns'],span['off_ns'])
 for frame in span['stack']:
  if 'libmain.so' in frame['file']:frame['symbol']=decode(frame['address'])
 d['first_native'][next((x['symbol'] for x in span['stack'] if 'libmain.so' in x['file']),'<no native frame>')]+=span['off_ns']
 for api in set(x['symbol'] for x in span['stack'] if re.fullmatch(r'gl[A-Z]\w*',x['symbol'])):d['GL'][api]+=span['off_ns']
scheduler=[]
for tid,d in sorted(off.items(),key=lambda item:item[1]['ns'],reverse=True):
 row={'tid':tid,'thread':names.get(tid,'<unknown>'),'complete_sampled_intervals':d['count'],'off_ms':d['ns']/1e6,'max_ms':d['max_ns']/1e6}
 for label in ['first_native','GL']:row[label]=[{'name':k,'off_ms':v/1e6} for k,v in d[label].most_common(10)]
 scheduler.append(row)
result={'passed':True,'raw_text_CPU_samples_exact':len(raw),'estimated_sample_cpu_ms_total':total/1e6,'CPU':cpu,'scheduler':scheduler,'scheduler_join':{k:joined[k] for k in ['observed_ns','max_sample_to_switch_ns','unmatched','pending_edge_samples','open_edge_switches']},'source_files_sha256':{f:hashlib.sha256((case/f).read_bytes()).hexdigest() for f in ['offcpu-samples.txt','offcpu-dump.txt']},'limits':'CPU-clock sample weights are estimates, not process-clock measurement. Captured app threads only, not external kernel workers. Inclusive GL contexts overlap. Off-core spans include blocked or runnable scheduling; not GPU duration or recoverable savings. Exact binary sized symbols, unresolved frames remain unknown. Observer-present data only.'}
(case/'APP-THREAD-PROFILE-GATE.json').write_text(json.dumps(result,indent=2)+'\n')
print(json.dumps({'threads_CPU':[{'tid':x['tid'],'name':x['thread'],'samples':x['samples'],'share':x['share_of_captured_CPU_percent'],'cpus':x['cpu_ids_percent']} for x in cpu],'owner_wait':next(x for x in scheduler if x['tid']==r['owner_tid'])},indent=2))
