from pathlib import Path
import xml.etree.ElementTree as E,collections,csv,json,bisect,sys
R=Path('/Volumes/Fast/GPT/cara-m1-private-byte-output-20261209/artifacts/m4-cpu-only-trace-20261211');n=sys.argv[1]
def indexes(tree):return {x.get('id'):x for x in tree.iter() if x.get('id')}
def resolve(x,ids):return ids[x.get('ref')] if x.get('ref') else x
s=E.parse(R/(n+'-signposts.xml')).getroot();ids=indexes(s);marks={};owner=None
for row in s.findall('.//row'):
 e=list(row)
 if resolve(e[6],ids).get('fmt')!='CaraRefreshBoundary':continue
 f=int(resolve(next(x for x in resolve(e[11],ids) if x.tag=='uint64'),ids).text);t=int(resolve(e[0],ids).text);tid=resolve(resolve(e[1],ids).find('tid'),ids).text
 if owner is None:owner=tid
 assert owner==tid
 if f in marks:assert marks[f]==t
 marks[f]=t
assert min(marks)<=678 and max(marks)>=2760
assert sorted(marks)==list(range(min(marks),max(marks)+1))
bounds=sorted((t,f) for f,t in marks.items());times=[t for t,f in bounds];tree=E.parse(R/(n+'-samples.xml')).getroot();ids=indexes(tree);D={}
for row in tree.findall('.//row'):
 e=list(row);t=int(resolve(e[0],ids).text);at=bisect.bisect_left(times,t)
 if not 0<at<len(times):continue
 f=bounds[at][1]
 if not (679<=f<=1200 or 2401<=f<=2760):continue
 thread=resolve(e[1],ids)
 if resolve(thread.find('tid'),ids).text!=owner:continue
 label='679-1200' if f<=1200 else '2401-2760';d=D.setdefault(label,{'self':collections.Counter(),'metal_self':collections.Counter(),'metal_callers':collections.Counter(),'copies':collections.Counter(),'pacing':0,'no_stack':0,'states':collections.Counter()});state=resolve(e[4],ids).get('fmt');w=int(resolve(e[5],ids).text);fs=[resolve(x,ids).get('name','') for x in resolve(e[6],ids).findall('frame')];d['states'][str(state)]+=w
 if not fs:d['no_stack']+=w;continue
 if any('nanosleep'==x or 'this_thread::sleep_for(' in x for x in fs):d['pacing']+=w;continue
 if state!='Running':continue
 d['self'][fs[0]]+=w
 native=[x for x in fs if 'Metal' in x and ('Cara::' in x or 'MetalGuest' in x)]
 if native:d['metal_self'][fs[0]]+=w;d['metal_callers'][native[0]]+=w
 if any(x in fs[0] for x in ('memcmp','memmove','memcpy')):d['copies'][' | '.join([fs[0]]+fs[1:4])]+=w
out={'scope':'Owner thread only, context-switch sample weights not CPU durations; pacing stacks excluded even when labelled Running. Fine clocks/counters OFF.','owner_tid':owner,'marker_coverage':[min(marks),max(marks)],'full_windows':[[679,1200],[2401,2760]],'cold531_covered':min(marks)<531,'segments':{}}
for key,d in D.items():
 v={k:[(name,round(w/1e6,4)) for name,w in d[k].most_common(35)] for k in ('self','metal_self','metal_callers','copies')};v.update(pacing_stack_weight_ms=d['pacing']/1e6,no_stack_weight_ms=d['no_stack']/1e6,states={k:w/1e6 for k,w in d['states'].items()});out['segments'][key]=v
(R/(n+'-CPU-CALLERS.json')).write_text(json.dumps(out,indent=2)+'\n')
for key,d in out['segments'].items():
 print(key);print('SELF',d['self'][:14]);print('METAL_CALLERS',[(s[:160],w) for s,w in d['metal_callers'][:14]])
