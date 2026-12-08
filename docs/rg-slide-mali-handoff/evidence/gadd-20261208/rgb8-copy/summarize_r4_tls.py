import runpy,re,collections,json
from pathlib import Path
p=Path(__file__).resolve().parent
# Reuse exact ELF membership and identity checks from the retained CPU reader.
d=runpy.run_path(str(p/'summarize_r4_cpu.py'))
counts=collections.Counter();rows=[]
for body in re.split(r'(?m)^sample:\n',d['text'])[1:]:
 body=re.split(r'(?m)^(?:context_switch|sample):',body)[0]
 if not re.search(r'^  event_type: cpu-clock$',body,re.M) or not re.search(r'^  thread_id: '+str(d['receipt']['owner_tid'])+'$',body,re.M):continue
 frames=[]
 for addr,file,name in re.findall(r'vaddr_in_file: ([0-9a-f]+)\n\s+file: (.*)\n\s+symbol: (.*)',body):
  if 'libmain.so' in file:name=d['decode'](addr,name)
  frames.append({'address':addr,'file':file,'name':name})
 if not frames or frames[0]['name']!='__emutls_get_address':continue
 counts[tuple(x['name'] for x in frames[1:5])]+=1;rows.append(frames)
out={'passed':True,'owner_tid':d['receipt']['owner_tid'],'tls_self_samples':len(rows),'owner_cpu_samples':d['result'][str(d['receipt']['owner_tid'])]['samples'],'callers':[{'stack':list(k),'samples':v} for k,v in counts.most_common()],'raw_stacks':rows,'limits':'Diagnostic sampled CPU context; no timing win or causal proof. Return PCs and exact sized ELF function membership; no source line inference.'}
(p/'R4/TLS-SAMPLE-GATE.json').write_text(json.dumps(out,indent=2)+'\n')
print('TLS caller groups:',json.dumps({str(k):v for k,v in counts.most_common(8)},indent=2))
