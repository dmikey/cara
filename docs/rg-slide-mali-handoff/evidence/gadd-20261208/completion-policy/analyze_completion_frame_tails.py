from pathlib import Path
import re,json,collections,statistics
p=Path(__file__).resolve().parent;result={};maps={}
for case in ['L5','N5','N6','L6']:
 r=json.loads((p/case/'RECEIPT.json').read_text());g=json.loads((p/case/'MEASUREMENT-GATE.json').read_text());assert r['passed'] and g['passed']
 lines=[s for s in (p/case/'logcat.txt').read_text().splitlines() if re.match(r'^\s*[\d.]+\s+'+str(r['pid'])+r'\s+'+str(r['owner_tid'])+r'\s+',s)]
 samples={}
 for line in lines:
  if 'frame_samples_v2 ' not in line:continue
  m=re.search(r'values=(\d+:\d+(?:,\d+:\d+)*) done=1$',line);assert m
  for v in m[1].split(','):
   f,ns=map(int,v.split(':'));assert f not in samples;samples[f]=ns
 samples={f:ns for f,ns in samples.items() if 121<=f<=720};assert len(samples)==600
 assert max(samples.values())/1e6==g['worst_ms']
 maps[case]=samples
 result[case]={'above40ms':[{'frame':f,'ms':n/1e6} for f,n in samples.items() if n>40000000],'top12':[{'frame':f,'ms':n/1e6} for f,n in sorted(samples.items(),key=lambda x:x[1],reverse=True)[:12]],'window_means':[{'start':start,'mean_ms':statistics.mean(samples[f] for f in range(start,start+120))/1e6} for start in [121,241,361,481,601]]}
slow_on=set(f for f in maps['N5'] if maps['N5'][f]>40000000 and maps['N6'][f]>40000000)
out={'passed':True,'cases':result,'both_ON_over40ms_same_refreshes':[{'frame':f,**{k:maps[k][f]/1e6 for k in maps}} for f in sorted(slow_on)],'limits':'Retained quiet frame identity only. Same refresh does not identify a GPU command, shader or host clock interval; no driver/GPU duration inferred.'}
(p/'COMPLETION-TAIL-IDENTITY.json').write_text(json.dumps(out,indent=2)+'\n')
print(json.dumps({'shared_ON_over40ms':out['both_ON_over40ms_same_refreshes'],'top12':{k:v['top12'] for k,v in result.items()}},indent=2))
