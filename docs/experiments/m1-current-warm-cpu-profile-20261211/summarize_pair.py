from pathlib import Path
import json,csv,math,statistics,hashlib,sys
sys.dont_write_bytecode=True
r=Path(__file__).resolve().parent;out=r/'runtime-attempt-1';full=json.loads((out/'REPORT.json').read_text());assert full['passed']and len(full['cases'])==2
helpers=Path('/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-parallel-resume-20261207/runtime-prep/helpers');sys.path.insert(0,str(helpers));import replay_dual as d
result={};work=None
for c in full['cases']:
 name=c['name'];p=out/name;g=json.loads((p/'FINAL-TRACE-GATE.json').read_text());assert g['passed'];rows=d.read_ledger(p/'guest',c['backend']);assert [x['refresh']for x in rows]==list(range(3001 if c['backend']=='metal' else 3002))
 current=[tuple(row[k]for k in d.STATE)for row in rows if row['refresh']<=3000]
 if work is None:work=current
 else:assert work==current
 values=[x['elapsed_ns']/1e6 for x in rows[2401:2801]]
 roi=json.loads((p/'CPU-ROI.json').read_text());native=c['process']
 summary={'warm_refreshes':[2401,2800],'process_cpu_ms_per_refresh':(rows[2800]['process_cpu_ns']-rows[2400]['process_cpu_ns'])/400/1e6,'owner_cpu_ms_per_refresh':(rows[2800]['owner_cpu_ns']-rows[2400]['owner_cpu_ns'])/400/1e6,'elapsed_mean_ms':statistics.mean(values),'p50_ms':statistics.median(values),'p99_ms':sorted(values)[math.ceil(len(values)*.99)-1],'worst_ms':max(values),'worst_refresh':rows[2401+values.index(max(values))]['refresh'],'slowest120_ms':max(statistics.mean(values[i:i+120])for i in range(281)),'native_wall_s':native['native_or_stage_launch_to_observed_reap_seconds'],'native_lifetime_cpu_s':native['wait4']['total_seconds'],'native_lifetime_user_s':native['wait4']['user_seconds'],'native_lifetime_kernel_s':native['wait4']['kernel_seconds'],'running_samples':roi['sample_count'],'owner_running_samples':roi['threads'][str(g['owner_thread_id'])]['sample_count'],'resolved_kernel_samples':g['usable_native_kernel_samples'],'exclusive_sample_categories':roi['exclusive_categories'],'sample_marker_duration_s':(int(g['marker_times_ns']['2800'])-int(g['marker_times_ns']['2400']))/1e9,'selected_both_lcd_state_work_files_exact_within_renderer':c['retained_same_renderer']['exact_both_lcds_and_work'],'profile_gate_sha256':hashlib.sha256((p/'FINAL-TRACE-GATE.json').read_bytes()).hexdigest()}
 if c['backend']=='metal':
  qs=list(csv.DictReader((p/'guest/metal-queue-policy.csv').open()));sel=[x for x in qs if int(x['refresh'])-119>2400 and int(x['refresh'])<=2800]
  summary['accepted_complete_policy_samples']=120*len(sel)
  summary['queue_wait_ms_per_accepted_sample']=statistics.mean(int(x['queue_wait_ns'])/1e6 for x in sel)if sel else None
  summary['arena_wait_ms_per_accepted_sample']=statistics.mean(int(x['upload_wait_ns'])/1e6 for x in sel)if sel else None
 result[name]=summary
report={'passed':True,'cases':result,'shared3001_guest_state_and_work_rows_exact_between_renderers':True,'terminal_refresh_by_backend':{'M1':3000,'G1':3001},'original_user_data_unchanged':full['original_user_data_unchanged'],'scope':'ONE physicallymeasured M1JITMetalbytes-onlyON andONEOpenGLcurrentfdfdiagnostic, fixed100%guestCPU/frameSkipOFF/all4/sound/1x/cap100. Actualunderhostload+profiler, notquietgain or activation. Freshlocalcaches/driverwarmthunknown. CPU/elapsed/GPU/sampleweights overlap andnotadded. Differentthread architectures andsamplingbias; weightsnotCPUdurations. Selected withinrendererLCDexact; knowncrossrenderercolor differences retained. Shared0..3000state/workledger exact; GLnormalbenchmarkproducesoneextra3001terminalrefresh, so no identicalwholeprocessworkclaim. Normalboottitle/intro/Gadd notmansionGate.'}
(r/'ACTUAL-REPORT.json').write_text(json.dumps(report,indent=2)+'\n')
for n,s in result.items():print(n,{k:v for k,v in s.items()if k not in ['exclusive_sample_categories','profile_gate_sha256']})
