"""Offline arithmetic over completed native ledgers; no additional runs."""
from pathlib import Path
import csv,json,statistics,math,sys
sys.path.insert(0,'/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-parallel-resume-20261207/runtime-prep/helpers')
import replay_dual as d
out=Path('/Volumes/Fast/GPT/cara-m1-private-byte-output-20261209/artifacts/m1-completion-policy-reference-20261211/comparison-attempt-1')
j=json.loads((out/'REPORT.json').read_text());assert j['passed'];result={}
assert [c['name'] for c in j['cases']]==['G1','O1','S1','S2','O2','G2']
assert all(c['passed'] and c['process']['passed'] and c['process']['reaped'] and not c['process']['cleanup'] and not c['process']['session_members_after_reap'] for c in j['cases'])
for c in j['cases']:
 rows=d.read_ledger(out/c['name']/'guest',c['backend']);assert d.stats(rows)==c['stats'];w={}
 for name,start,stop in [('main',2400,2800),('late',2800,3000),('whole',0,3000)]:
  a=rows[start+1:stop+1];v=[x['elapsed_ns']/1e6 for x in a];n=stop-start
  w[name]={'mean':statistics.mean(v),'p50':statistics.median(v),'p99':sorted(v)[math.ceil(n*.99)-1],'max':max(v),'worst_refresh':a[v.index(max(v))]['refresh'],'worst_rolling_120':max(statistics.mean(v[i:i+120]) for i in range(n-119)),'process_cpu_ms_per_refresh':(rows[stop]['process_cpu_ns']-rows[start]['process_cpu_ns'])/n/1e6,'owner_cpu_ms_per_refresh':(rows[stop]['owner_cpu_ns']-rows[start]['owner_cpu_ns'])/n/1e6}
 p=c['process'];result[c['name']]={'windows':w,'lifetime_cpu_s':p['wait4']['total_seconds'],'native_wall_s':p['native_or_stage_launch_to_observed_reap_seconds'],'lifetime_user_cpu_s':p['wait4']['user_seconds'],'lifetime_kernel_cpu_s':p['wait4']['kernel_seconds']}
for c in result.values():
 assert all(math.isfinite(v) and v>=0 for w in c['windows'].values() for v in w.values())
 assert all(math.isfinite(c[k]) and c[k]>=0 for k in ('lifetime_cpu_s','native_wall_s','lifetime_user_cpu_s','lifetime_kernel_cpu_s'))
off=[result[n] for n in ('O1','O2')];on=[result[n] for n in ('S1','S2')]
def evaluate(values_off,values_on):
 drift=abs(values_off[1]-values_off[0]);margin=min(values_off)-max(values_on)
 return {'off':values_off,'on':values_on,'off_drift':drift,'closest_margin':margin,'both_on_beyond_off_drift':margin>drift,'on_beyond_off_worst_plus_drift':max(values_on)>max(values_off)+drift}
primary=evaluate([x['windows']['main']['process_cpu_ms_per_refresh'] for x in off],[x['windows']['main']['process_cpu_ms_per_refresh'] for x in on]);guards={}
for w in ('main','late','whole'):
 for metric in ('mean','p99','max','worst_rolling_120','process_cpu_ms_per_refresh'):
  guards[w+'/'+metric]=evaluate([x['windows'][w][metric] for x in off],[x['windows'][w][metric] for x in on])
for m in ('lifetime_cpu_s','native_wall_s'):guards[m]=evaluate([x[m] for x in off],[x[m] for x in on])
support=any(guards[m]['both_on_beyond_off_drift'] for m in ('lifetime_cpu_s','native_wall_s'));regression=any(x['on_beyond_off_worst_plus_drift'] for x in guards.values())
r={'correctness_pass':True,'cases':result,'primary':primary,'guards':guards,'support':support,'regression':regression,'performance_gate_pass':primary['both_on_beyond_off_drift'] and support and not regression,'scope':'One six-case OpenGL/MetalOFF/ON/ON/OFF/OpenGL bracket. Normal boot intro/title/Gadd selected captures exact within renderer; unknown private driver cache warmth. CPU scopes overlap wall and are not added. Current-read/input-upload totals and active packing checked separately. Existing104scalarCPUproof+actualMaccodegen+samebinarynormalbootOFF/ONexactgameplaywork/state/files/selectedbothLCD/actualpointermarker proof passed. Packing staysON; only live completion-policy reference toggles; bytes-only transfer staysON;query/fragmentOFF;packing/cache24ON; no hard GPU timing or cold-driver claim. Primary process CPU must beat both OFFs beyond drift, with native wall or lifetime CPU support and no guarded tails/wait shift regression.'}
(out/'PERFORMANCE-ANALYSIS.json').write_text(json.dumps(r,indent=2)+'\n');print(json.dumps(r,indent=2))
