"""Offline final gate. No new native or changed arithmetic thresholds."""
from pathlib import Path
import json,hashlib
root=Path(__file__).resolve().parent;out=root/'comparison-attempt-1'
report=json.loads((out/'REPORT.json').read_text());assert report['passed']and len(report['cases'])==6
perf=json.loads((out/'PERFORMANCE-ANALYSIS.json').read_text());wait=json.loads((out/'WAIT-ANALYSIS.json').read_text());veto=[];detail={}
for metric in ['queue_wait_ms_per_sample','upload_wait_ms_per_sample']:
 off=[wait['cases'][n][metric]for n in ['O1','O2']];on=[wait['cases'][n][metric]for n in ['S1','S2']]
 drift=abs(off[1]-off[0]);regressed=max(on)>max(off)+drift
 detail[metric]={'off':off,'on':on,'off_drift':drift,'veto':regressed}
 if regressed:veto.append(metric)
assert all(wait['cases'][n]['samples']>0 for n in ['O1','S1','S2','O2'])
passed=perf['performance_gate_pass']and not veto
sha=lambda p:hashlib.sha256(p.read_bytes()).hexdigest()
result={'passed':passed,'decision':'LIMITED_PRIVATE_PERFORMANCE_PASS'if passed else'CLOSE_OFF','correctness_passed':True,'original_performance_gate_passed':perf['performance_gate_pass'],'wait_veto':veto,'wait_detail':detail,'default_activation':False,'files':{n:sha(out/n)for n in ['REPORT.json','PERFORMANCE-ANALYSIS.json','WAIT-ANALYSIS.json']},'scope':'Predeclared originalprimary/support/allwindowCPUwalltailguards plus conservativequeue/arena sampledmean veto. Differentacceptedpolicycoverage reportednotextrapolated; noallGPUwaits/statisticalcertainty/universaltitleclaim. No automaticdefault/appchange.'}
(out/'FINAL-TIMING-GATE.json').write_text(json.dumps(result,indent=2)+'\n');print(result['decision'])
