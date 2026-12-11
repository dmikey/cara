from pathlib import Path
import xml.etree.ElementTree as E,collections,json,bisect,sys
R=Path(sys.argv[1]);n=sys.argv[2];s=E.parse(R/(n+'-signposts.xml')).getroot();ids={x.get('id'):x for x in s.iter() if x.get('id')}
def resolve(x):return ids[x.get('ref')] if x.get('ref') else x
marks={};owner=None
for row in s.findall('.//row'):
 e=list(row)
 if resolve(e[6]).get('fmt')!='CaraRefreshBoundary':continue
 f=int(resolve(next(x for x in resolve(e[11]) if x.tag=='uint64')).text);t=int(resolve(e[0]).text);tid=resolve(resolve(e[1]).find('tid')).text
 if owner is None:owner=tid
 if f in marks:assert marks[f]==t
 marks[f]=t
assert min(marks)<=678 and max(marks)>=2760
assert sorted(marks)==list(range(min(marks),max(marks)+1))
bounds=sorted((t,f) for f,t in marks.items());times=[x[0] for x in bounds];s=E.parse(R/(n+'-samples.xml')).getroot();ids={x.get('id'):x for x in s.iter() if x.get('id')};D={}
for row in s.findall('.//row'):
 e=list(row);t=int(resolve(e[0]).text);at=bisect.bisect_left(times,t)
 if not 0<at<len(times):continue
 f=bounds[at][1]
 if not (679<=f<=1200 or 2401<=f<=2760):continue
 thread=resolve(e[1]);tid=resolve(thread.find('tid')).text
 if tid==owner or resolve(e[4]).get('fmt')!='Running':continue
 fs=[resolve(x).get('name','') for x in resolve(e[6]).findall('frame')]
 if not fs or any(x=='nanosleep' or 'this_thread::sleep_for(' in x for x in fs):continue
 key='679-1200' if f<=1200 else '2401-2760';d=D.setdefault(key,{'self':collections.Counter(),'paths':collections.Counter(),'threads':collections.Counter()});w=int(resolve(e[5]).text);d['self'][fs[0]]+=w;d['paths'][' -> '.join(fs[:7])]+=w;d['threads'][thread.get('fmt','')+' tid='+tid]+=w
out={'scope':'Target-process non-owner Running sample weights, excluding pacing/no-stack. Not per-thread CPU durations, no utilization or hard frequency inference. Inclusive context-switch weights vary.','owner_tid':owner,'marker_coverage':[min(marks),max(marks)],'full_windows':[[679,1200],[2401,2760]],'segments':{}}
for k,d in D.items():out['segments'][k]={q:[(s,w/1e6) for s,w in c.most_common(20)] for q,c in d.items()}
(R/(n+'-WORKER-CALLERS.json')).write_text(json.dumps(out,indent=2)+'\n')
print(n)
for k,d in out['segments'].items():print(k,d['self'][:10]);print('THREADS',d['threads'][:8]);print('PATHS',[(s[:280],w) for s,w in d['paths'][:5]])
