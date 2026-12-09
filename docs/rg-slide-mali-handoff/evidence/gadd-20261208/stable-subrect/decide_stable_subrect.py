from pathlib import Path
import json,re
p=Path(__file__).parent
cases={}
for name in ['CSO1','CSN1','CSN2','CSO2']:
 r=json.loads((p/name/'RECEIPT.json').read_text());m=json.loads((p/name/'MEASUREMENT-GATE.json').read_text());assert r['passed'] and m['passed'];assert not r.get('cleanup_error')
 cases[name]={**m,'native_launch_to_stop_seconds':r['duration_to_stop_seconds'],'process_lifetime_cpu_seconds':r['process_lifetime_cpu_seconds']}
off=[cases[n] for n in ['CSO1','CSO2']];on=[cases[n] for n in ['CSN1','CSN2']]
def bounds(k):
 a,b=[x[k] for x in off];return dict(off_min=min(a,b),off_max=max(a,b),off_drift=abs(a-b),on_min=min(x[k] for x in on),on_max=max(x[k] for x in on))
metrics={k:bounds(k) for k in ['owner_cpu_ms_per_refresh','wall_ms_per_refresh','p99_ms','worst_ms','native_launch_to_stop_seconds','process_lifetime_cpu_seconds']}
checks={}
for k in ['owner_cpu_ms_per_refresh','wall_ms_per_refresh','p99_ms','worst_ms']:
 d=metrics[k];checks[k]=d['off_min']-d['on_max']>d['off_drift']
for k in ['native_launch_to_stop_seconds','process_lifetime_cpu_seconds']:
 d=metrics[k];checks[k]=d['on_max']<=d['off_max']+d['off_drift']
r={'valid_quartet':True,'adopt':all(checks.values()),'checks':checks,'metrics':metrics,'cases':cases,'decision':('PASS isolated adoption gates; separate integration review required' if all(checks.values()) else 'CLOSED OFF; no repeat or default change'),'all_native_and_transport_gates_pass':True,'full_protocol':'36chunks+600scored raw frames each; no proof readbacks, per-draw/category clocks or external observers'}
(p/'STABLE-SUBRECT-TIMING-DECISION.json').write_text(json.dumps(r,indent=2));print(json.dumps({'adopt':r['adopt'],'checks':checks,'metrics':metrics},indent=2))
