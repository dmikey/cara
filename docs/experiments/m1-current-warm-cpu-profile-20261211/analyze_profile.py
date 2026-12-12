import sys,json,xml.etree.ElementTree as E,subprocess,hashlib
from pathlib import Path
sys.dont_write_bytecode=True
r=Path(__file__).resolve().parent;assert len(sys.argv)==2 and sys.argv[1]in('M1','G1');label=sys.argv[1];p=r/'runtime-attempt-1'/label
case=json.loads((p/'NATIVE-RESULT.json').read_text());trace=json.loads((p/'RECORDER.json').read_text())
assert case['passed']and case['process']['passed']and case['process']['reaped']and not case['process']['cleanup']and not case['process']['session_members_after_reap']
assert trace['passed']and trace['reaped']and not trace['cleanup']and not trace['session_members_after_reap']
import csv
thread_rows=list(csv.DictReader((p/'guest/native-replay-thread-cpu.csv').open()))
assert thread_rows and all(int(x['pid'])==case['process']['pid']for x in thread_rows)
owners={int(x['owner_id'])for x in thread_rows};assert len(owners)==1
v={'passed':True,'native_passed':True,'trace':{'recorded':True,'group_empty':True},'case':{'pid':case['process']['pid'],'thread_cpu':{'roi':{'threads':[{'owner':True,'thread_id':next(iter(owners))}]}}},'comparison':case['retained_same_renderer'],'source_ready_sha256':hashlib.sha256((r/'SOURCE-READY.json').read_bytes()).hexdigest()}
pid=v['case']['pid'];toc=E.parse(p/'toc.xml');proc=toc.find('.//info/target/process');device=toc.find('.//info/target/device');assert int(proc.attrib['pid'])==pid and device.attrib['platform']=='macOS'
tables=[x for x in toc.iter('table') if x.attrib.get('schema')=='time-profile'];assert len(tables)==1 and tables[0].attrib['record-waiting-threads']=='0' and tables[0].attrib['needs-kernel-callstack']=='1' and tables[0].attrib['context-switch-sampling']=='0' and tables[0].attrib['high-frequency-sampling']=='0'
x=E.parse(p/'signposts.xml').getroot();ids={e.attrib['id']:e for e in x.iter() if 'id' in e.attrib}
def res(e):
 while e is not None and 'ref' in e.attrib:e=ids[e.attrib['ref']]
 return e
def val(e):
 e=res(e);return (e.text or '').strip() if e is not None else ''
columns=[c.findtext('mnemonic') for c in next(x.iter('schema'))];points={};duplicates=0
owner=[t['thread_id'] for t in v['case']['thread_cpu']['roi']['threads'] if t['owner']];assert len(owner)==1
for row in x.iter('row'):
 cells=dict(zip(columns,row))
 if val(cells['name'])!='CaraReplayBoundary':continue
 assert val(cells['subsystem'])=='com.dmikey.cara.performance' and val(cells['category'])=='PointsOfInterest'
 assert int(val(res(cells['process']).find('pid')))==pid
 assert int(val(res(cells['thread']).find('tid')))==owner[0]
 metadata=res(cells['message']);assert val(cells['format-string'])=='refresh=%{public}u' and ''.join(val(n) for n in metadata).startswith('refresh=')
 values=[int(val(n)) for n in metadata if res(n).tag=='uint64'];assert len(values)==1
 frame=values[0];assert frame in (2400,2800)
 ns=int(val(cells['time']));assert ns>0
 if frame in points:assert points[frame]==ns;duplicates+=1
 points[frame]=ns
assert set(points)=={2400,2800} and 0<points[2400]<points[2800]
assert 0<points[2800]-points[2400]<60*10**9
out=p/'CPU-ROI.json';assert not out.exists()
subprocess.run([sys.executable,r/'analyze_kernel_samples.py','--samples',p/'samples.xml','--pid',str(pid),'--start-ns',str(points[2400]),'--end-ns',str(points[2800]),'--output',out],check=True)
roi=json.loads(out.read_text());assert roi['passed'] and roi['window']['exact_guest_roi'] and roi['sample_count']>0 and set(roi['thread_states'])=={'Running'}
# Ensure recorded CPU samples span both guest markers, not just an overlapping subset.
y=E.parse(p/'samples.xml').getroot();sample_ids={e.attrib['id']:e for e in y.iter() if 'id' in e.attrib};times=[]
for node in y.findall('node'):
 schema=node.find('schema')
 if schema is None or schema.attrib.get('name')!='time-profile':continue
 columns=[c.findtext('mnemonic')for c in schema]
 for row in node.findall('row'):
  cells=dict(zip(columns,row))
  proc=cells['process']
  while 'ref'in proc.attrib:proc=sample_ids[proc.attrib['ref']]
  pc=proc.find('pid')
  while 'ref'in pc.attrib:pc=sample_ids[pc.attrib['ref']]
  if int(pc.text)!=pid:continue
  cell=cells['time']
  while 'ref'in cell.attrib:cell=sample_ids[cell.attrib['ref']]
  times.append(int(cell.text))
assert min(times)<=points[2400] and max(times)>=points[2800]
# Require usable kernel frames on this actual native PID; never infer from PID0 or global samples.
from collections import Counter
ids=sample_ids
kernel_threads={};kernel_symbols=Counter();native_samples=0;kernel_samples=0
for node in y.findall('node'):
 schema=node.find('schema')
 if schema is None or schema.attrib.get('name')!='time-profile':continue
 columns=[c.findtext('mnemonic') for c in schema]
 for row in node.findall('row'):
  cells=dict(zip(columns,row))
  if int(val(res(cells['process']).find('pid')))!=pid:continue
  ns=int(val(cells['time']))
  if not points[2400]<=ns<points[2800]:continue
  assert val(cells['thread-state'])=='Running'
  native_samples+=1;tid=int(val(res(cells['thread']).find('tid')));weight=int(val(cells['weight']))
  found=[]
  for f in res(cells['stack']).findall('frame'):
   f=res(f);binary=res(f.find('binary'))
   name=binary.attrib.get('name','') if binary is not None else ''
   path=binary.attrib.get('path','') if binary is not None else ''
   kernel=(name in ('kernel','mach_kernel') or name.startswith('kernel.release')) and path.startswith(('/System/Library/Kernels/','/System/Library/KernelCollections/'))
   symbol=f.attrib.get('name','')
   if kernel and symbol and symbol not in ('???','<redacted>','<unknown>','Unknown','unknown') and not symbol.startswith(('0x','<unresolved>')):found.append((name,symbol))
  if found:
   kernel_samples+=1
   t=kernel_threads.setdefault(str(tid),{'samples':0,'weight_ns':0,'symbols':Counter()})
   t['samples']+=1;t['weight_ns']+=weight
   for key in set(found):kernel_symbols[key]+=weight;t['symbols'][key]+=weight
assert native_samples==roi['sample_count'] and kernel_samples>0,'No usable native-process kernel stack samples; stop without GL or retry'
for t in kernel_threads.values():t['symbols']=[{'module':m,'symbol':n,'inclusive_weight_ns':w} for (m,n),w in t['symbols'].most_common(20)]
kernel_report={'passed':True,'native_pid':pid,'native_running_samples':native_samples,'kernel_stack_samples':kernel_samples,'threads':kernel_threads,'inclusive_kernel_symbols':[{'module':m,'symbol':n,'inclusive_weight_ns':w} for (m,n),w in kernel_symbols.most_common(40)],'scope':'Resolved own-native-process kernel frame incidence/inclusive weights; symbols overlap and are not measured kernel/API durations. No global PID0 inference.'}
(p/'KERNEL-STACKS.json').write_text(json.dumps(kernel_report,indent=2)+'\n')
gate={'passed':True,'source_ready_sha256':v['source_ready_sha256'],'native_pid':pid,'native_selected_both_lcd_state_work_files_passed':v['comparison']['exact_both_lcds_and_work'],'owner_thread_id':owner[0],'marker_times_ns':points,'duplicate_model_rows_deduplicated':duplicates,'roi_sample_count':roi['sample_count'],'roi_sample_weights_sha256':hashlib.sha256(out.read_bytes()).hexdigest(),'record_waiting_threads':False,'kernel_callstacks':True,'source_runner_sha256':hashlib.sha256(Path(__file__).read_bytes()).hexdigest(),'scope':'Ownprocess runningCPU samples aligned byexact2400/2800 markers. Weight is statisticalsample contribution, not individualCPUduration orphysicalGPUtime; Kernel frame symbols are statistical observations, not perAPI measured durations or a quiet performance comparison. Native selectedcorrectness, stable ownPID/ownerID threadCSV andclean groups passed; raw taskcounterABI not reinterpreted by this reader. Rawtoc/environment remainprivate; summaries whitelist safe fields.'}
gate.update(native_result_sha256=hashlib.sha256((p/'NATIVE-RESULT.json').read_bytes()).hexdigest(),toc_sha256=hashlib.sha256((p/'toc.xml').read_bytes()).hexdigest(),signposts_sha256=hashlib.sha256((p/'signposts.xml').read_bytes()).hexdigest(),samples_sha256=hashlib.sha256((p/'samples.xml').read_bytes()).hexdigest())
gate['usable_native_kernel_samples']=kernel_samples;gate['kernel_stacks_sha256']=hashlib.sha256((p/'KERNEL-STACKS.json').read_bytes()).hexdigest()
assert gate['native_selected_both_lcd_state_work_files_passed'];(p/'TRACE-GATE.json').write_text(json.dumps(gate,indent=2)+'\n')
print('PASS exact CPU ROI',label,'400refreshes;',roi['sample_count'],'running samples; complete marker coverage')

# Only final clean receipts permit the second backend.
receipts={}
for name in ['recorder','export-toc','export-signposts','export-samples']:
 receipt=p/name/'PROCESS.json';row=json.loads(receipt.read_text())
 assert row['passed']and row['reaped']and row['exit']==0 and not row['cleanup']and not row['session_members_after_reap']
 receipts[name]=hashlib.sha256(receipt.read_bytes()).hexdigest()
gate['postexit_receipts_sha256']=receipts
gate['recorder_result_sha256']=hashlib.sha256((p/'RECORDER.json').read_bytes()).hexdigest()
(p/'PROVISIONAL-TRACE-GATE.json').write_text(json.dumps(gate,indent=2)+'\n')
