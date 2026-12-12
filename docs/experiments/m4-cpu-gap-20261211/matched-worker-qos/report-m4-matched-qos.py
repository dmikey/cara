from pathlib import Path
import csv,json,statistics,hashlib
R=Path('/Volumes/Fast/GPT/cara-m1-private-byte-output-20261209/artifacts/m4-matched-worker-qos-20261211');names=('gles-d1','metal-d1','metal-q1','gles-q1','gles-q2','metal-q2','metal-d2','gles-d2');D={}
for n in names:
 d=R/(n+'-attempt-1');a=json.loads((d/'RESULT.json').read_text());assert a['passed'] and json.loads((d/'FULL-GATE.json').read_text())['passed'];p={int(x['refresh']):int(x['elapsed_ns'])/1e6 for x in csv.DictReader((d/'guest/refresh-timing.csv').open())};a['late']={'refresh2706_ms':p[2706],'sum2704_2708_ms':sum(p[f] for f in range(2704,2709))};a['opening']={'refresh531_ms':p[531],'sum529_540_ms':sum(p[f] for f in range(529,541))};D[n]=a

def compare(off,on):
 drift=abs(off[1]-off[0]);margin=min(off)-max(on);return dict(off=off,on=on,off_drift=drift,both_on_margin=margin,beyond_drift=margin>drift,regression_beyond_drift=max(on)>max(off)+drift,mean_off=statistics.mean(off),mean_on=statistics.mean(on),mean_reduction=statistics.mean(off)-statistics.mean(on))
M={}
for backend in ('metal','gles'):
 off=[D[backend+'-d'+str(i)] for i in (1,2)];on=[D[backend+'-q'+str(i)] for i in (1,2)];metrics={}
 for segment in ('1-3000','1-600','601-1200','2401-2760'):
  for k in ('owner_cpu_ms_per_refresh','process_cpu_ms_per_refresh','p99_ms','worst_ms'):metrics[segment+'/'+k]=compare([x['timing'][segment][k] for x in off],[x['timing'][segment][k] for x in on])
 for kind in ('late','opening'):
  for k in off[0][kind]:metrics[k]=compare([x[kind][k] for x in off],[x[kind][k] for x in on])
 metrics['slowest_rolling120_mean']=compare([x['slowest_rolling120']['mean_ms'] for x in off],[x['slowest_rolling120']['mean_ms'] for x in on])
 regressions=[k for k,v in metrics.items() if v['regression_beyond_drift']];primary=all(metrics[s+'/process_cpu_ms_per_refresh']['beyond_drift'] for s in ('601-1200','2401-2760'));M[backend]={'primary_cpu_passed':primary,'regressions':regressions,'metrics':metrics}
passed=M['metal']['primary_cpu_passed'] and not M['metal']['regressions'] and not M['gles']['regressions']
report={'decision':'ACCEPT_PRIVATE_ONLY' if passed else 'CLOSE_OFF','all_case_gates_passed':True,'source_revision':json.loads((R/'SOURCE-READY.json').read_text())['revision'],'backend_results':M,'cases':D,'default_enabled':False,'limits':['First short currentM4 matchedpriority experiment; two processes per backend/priority, no statisticalconfidence/universalclaim.','Actual ownerQoS setter0/endclass33 verified for requestedInteractive; default initial/end21. This is not P/Ecore placement, frequency or retiredinstruction evidence.','No guestclock/ticks/work/algorithm/submission/resourcepolicy changes. All previously rejected renderer optimizations stay0; parser1/parallelMSL1/packing1/cache24/bytesonly1 retained forMetal.','Each backend selectedbothLCDs/work/guestfiles match retained controls. Lower sampled panels blank, notGate traversal, no wholeVRAM/crossrenderer exactpixels/audio listening proof.','Fresh localCara caches, private drivercache preserved andwarmthunknown; no drivercold claim.','CPU/time scopes overlap; do not add.100% pacing means wallmean near16.7ms does not establish uncappedheadroom.'],'artifacts':str(R)}
(R/'ACTUAL-REPORT.json').write_text(json.dumps(report,indent=2)+'\n');lines=['# M4 matched worker QoS, 2026-12-11','','Decision: **'+report['decision']+'**. All eight physical device case gates passed. The scheduling hint is isolated from renderer changes.','','| Case | Observed QoS | Warm owner CPU/ref | Warm process CPU/ref | Warm p99 | Warm worst | Opening531 |','| --- | ---: | ---: | ---: | ---: | ---: | ---: |']
for n,a in D.items():
 t=a['timing']['2401-2760'];lines.append('|'+n+'|'+str(a['qos']['worker_qos_class_self'])+'|'+ '|'.join(f'{v:.6f}' for v in (t['owner_cpu_ms_per_refresh'],t['process_cpu_ms_per_refresh'],t['p99_ms'],t['worst_ms'],a['opening']['refresh531_ms']))+'|')
lines+=['','Values are milliseconds per refresh, except QoS class. Full metrics and drift guards in ACTUAL-REPORT.json.','',*['- '+s for s in report['limits']]];(R/'REPORT.md').write_text('\n'.join(lines)+'\n');print(json.dumps({'decision':report['decision'],'metal_regressions':M['metal']['regressions'],'gles_regressions':M['gles']['regressions'],'metal_warm_process':M['metal']['metrics']['2401-2760/process_cpu_ms_per_refresh'],'gles_warm_process':M['gles']['metrics']['2401-2760/process_cpu_ms_per_refresh']},indent=2))
