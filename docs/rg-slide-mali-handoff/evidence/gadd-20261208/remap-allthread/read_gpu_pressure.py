from pathlib import Path
import csv,json,math,sys
p=Path(__file__).resolve().parent/sys.argv[1]
rows=list(csv.DictReader((p/'gpu-counters.txt').read_text().splitlines()));assert 50<len(rows)<100
values=[];previous=None
for row in rows:
 d={k:float(v) for k,v in row.items()};assert all(math.isfinite(v) and v>=0 for v in d.values())
 dt=(d['monotonic_sample_request_ns']-d['driver_interval_begin_ns'])/1e9;assert 0<dt<.5
 if previous is not None:assert d['monotonic_sample_request_ns']>previous
 previous=d['monotonic_sample_request_ns'];d['dt']=dt;values.append(d)
seconds=sum(x['dt'] for x in values);gpu=sum(x['MaliGPUActiveCy'] for x in values);core=sum(x['MaliCoreActiveCy'] for x in values);assert gpu>0 and 0<core<=4*gpu
r={'passed':True,'samples':len(values),'driver_interval_seconds':seconds,'gpu_active_million_cycles_per_wall_s':gpu/seconds/1e6,'core_active_pct_of_4_times_gpu_active':100*core/(4*gpu),'fragment_queue_issue_wait_pct_gpu_active':100*sum(x['MaliFragQueueWaitIssueCy'] for x in values)/gpu,'tiler_position_wait_pct_gpu_active':100*sum(x['MaliTilerPosShadWaitCy'] for x in values)/gpu,'external_read_MB_per_s':sum(x['MaliExtBusRdBy'] for x in values)/seconds/1e6,'external_write_MB_per_s':sum(x['MaliExtBusWrBy'] for x in values)/seconds/1e6,'interval_weighted_reported_ALU_util':sum(x['MaliALUUtil']*x['dt'] for x in values)/seconds,'scope':'Devicewide incl compositor. GPU-active includes stalled work; no actual GPU frequency, wall-utilization percentage, exclusive stage time or bandwidth-saturation claim. Ratios overlap. ALU number is interval-weighted reported metric, not a new independently derived utilization.'}
(p/'GPU-PRESSURE-GATE.json').write_text(json.dumps(r,indent=2)+'\n');print(json.dumps(r,indent=2))
