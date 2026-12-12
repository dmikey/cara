from pathlib import Path
import csv,json
r=Path('/Volumes/Fast/GPT/cara-m1-private-byte-output-20261209/artifacts/m1-completion-policy-reference-20261211/comparison-attempt-1')
assert json.loads((r/'REPORT.json').read_text())['passed'];result={}
for name in ('O1','S1','S2','O2'):
 rows=list(csv.DictReader((r/name/'guest/metal-queue-policy.csv').open()))
 prev=0;selected=[]
 for row in rows:
  f=int(row['refresh']);assert f>prev;prev=f
  for k in ('slots','next_slots','p99_ns','queue_wait_ns','upload_wait_ns','pressure'):assert int(row[k])>=0
  assert int(row['pressure']) in (0,1)
  if f-119>2400 and f<=2800:
   selected.append({'start_refresh':f-119,'end_refresh':f,'samples':120,'queue_wait_ms_per_sample':int(row['queue_wait_ns'])/1e6,'upload_wait_ms_per_sample':int(row['upload_wait_ns'])/1e6,'slots':int(row['slots']),'next_slots':int(row['next_slots']),'pressure':int(row['pressure'])})
 assert selected
 result[name]={'complete_policy_windows':selected,'samples':120*len(selected),'queue_wait_ms_per_sample':sum(x['queue_wait_ms_per_sample'] for x in selected)/len(selected),'upload_wait_ms_per_sample':sum(x['upload_wait_ms_per_sample'] for x in selected)/len(selected)}
report={'cases':result,'scope':'Existing adaptive-queue CSV fields are ALREADY per-sample means over120 accepted EndRefresh samples, NOT cumulative sums. Only complete policy windows within2401..2800 selected. Startup/debugger samples over500ms reset counters; ROI quiet runs have all refreshes and no such elapsed. No extrapolation to uncovered leading/trailing frames, no final drain/readback or all GPU waits claim. Queue and arena means are separate from total CPU/native wall and not added to them.'}
(r/'WAIT-ANALYSIS.json').write_text(json.dumps(report,indent=2)+'\n')
for n,c in result.items():print(n,'samples',c['samples'],'queue ms/sample',c['queue_wait_ms_per_sample'],'upload ms/sample',c['upload_wait_ms_per_sample'])
