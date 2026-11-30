import json,hashlib,collections,xml.etree.ElementTree as E
from pathlib import Path
r=Path(__file__).resolve().parent
base=r/'ledger-cpu-poi-profile-1';result={'passed':False,'scope':'Exact2400..2800runningCPU sample attribution only; not quietcost/GPUtime/power or completekernelattribution. Focus groups overlap eachother; do not sum them.','source_revision':'6f6753994b3bb0c88165dd3a3ad777db12377aab','cases':{}}
sha=lambda p:hashlib.sha256(p.read_bytes()).hexdigest()
for backend in ['metal','gl']:
 p=base/backend;v=json.loads((p/'RESULT.json').read_text());gate=json.loads((p/'TRACE-GATE.json').read_text());roi=json.loads((p/'CPU-ROI.json').read_text())
 assert v['passed'] and gate['passed'] and v['case']['exit']==0 and v['case']['group_empty'] and v['trace']['group_empty'] and v['comparison']['exact_both_lcds_and_work']
 assert roi['sample_weight_ns']>0 and gate['roi_sample_weights_sha256']==sha(p/'CPU-ROI.json')
 xml=p/'export-1/samples.xml';assert xml.stat().st_size<=64*2**20
 root=E.parse(xml).getroot();ids={e.attrib['id']:e for e in root.iter() if 'id'in e.attrib}
 def res(e):
  while e is not None and 'ref'in e.attrib:e=ids[e.attrib['ref']]
  return e
 def val(e):
  e=res(e);return (e.text or '').strip() if e is not None else ''
 groups={k:collections.Counter() for k in ['resource_creation','queue_submission','memcmp','authority']}
 selected=0
 for node in root.findall('node'):
  schema=node.find('schema')
  if schema is None or schema.attrib.get('name')!='time-profile':continue
  columns=[x.findtext('mnemonic') for x in schema]
  for row in node.findall('row'):
   cells=dict(zip(columns,row));ns=int(val(cells['time']))
   if int(val(res(cells['process']).find('pid')))!=roi['pid'] or not roi['window']['start_ns']<=ns<roi['window']['end_ns'] or val(cells['thread-state'])!='Running':continue
   selected+=1;frames=[res(x).attrib.get('name','?') for x in res(cells['stack']).findall('frame')];text='\n'.join(frames);weight=int(val(cells['weight']))
   hits={'resource_creation':any(t in text for t in ['IOGPUResourceCreate','newTextureWithDescriptor','newBufferWithLength:','newBufferWithBytes:']),'queue_submission':'IOGPUCommandQueueSubmitCommandBuffers'in text,'memcmp':bool(frames and frames[0]=='_platform_memcmp'),'authority':any(t in text for t in ['MetalGuestAuthority','MetalSurfaceWriter','MetalProducerPredecessors'])}
   for name,hit in hits.items():
    if hit:
     # Whitelist code symbols only; no source paths/environment/ROM bytes.
     kept=tuple(f for f in frames if any(t in f for t in ['Cara::','OpenGL::','GLD','IOGPUResource','newBuffer','newTexture','submit','Submit','memcmp']))[:7]
     groups[name][kept]+=weight
 assert selected==roi['sample_count']
 result['cases'][backend]={'passed':True,'result_sha256':sha(p/'RESULT.json'),'trace_gate_sha256':sha(p/'TRACE-GATE.json'),'roi_sha256':sha(p/'CPU-ROI.json'),'source_ready_sha256':v['source_ready_sha256'],'sample_count':selected,'sample_weight_ns':roi['sample_weight_ns'],'exclusive_categories_percent':{k:x/roi['sample_weight_ns']*100 for k,x in roi['exclusive_categories'].items()},'focus_groups':{name:{'percent':sum(c.values())/roi['sample_weight_ns']*100,'top_callers':[{'symbols':stack,'percent':w/roi['sample_weight_ns']*100} for stack,w in c.most_common(6)]} for name,c in groups.items()},'instrumented_counters_not_quiet':{'process_cpu_ms':v['case']['stats']['process_cpu_ms_per_refresh'],'owner_cpu_ms':v['case']['stats']['owner_cpu_ms_per_refresh'],'kernel_cpu_ms':v['case']['task_counters']['roi']['system_cpu_ms_per_refresh']},'same_renderer_selected_both_screens_state_work_files_exact':True,'native_exit':0,'native_group_empty':True,'recorder_group_empty':True}
result.update(passed=True,analysis_source_sha256=sha(Path(__file__)),quiet_reference_sha256=sha(r/'native-publish-ledger-matched-1/RESULT.json'),quiet_reference_gap_ms_per_refresh=.9356899999999975,next_targets=['Submission boundaries and GPUcopy/display buffer lifetimes: no blanket batch/window change','Distinct exactnative graph Statusamortization at read-side NativeSegments/ResolveBytes: requires separatefailureproof, existingunsafe flagsremain0','Freshbufferallocation census/lifetimecontract for transferstaging: no reuseuntil lastconsumercompleted andallauthorityrefs released'],limits=['Singleprofileeachrenderer/statisticalsampling/possiblealiasing','No kernelcallstacks or completeprivatedriverinternals','ProfilerperturbedMetal19.990msCPU vsquiet17.101; donotreplacequiet.936gapwithprofiledifference','CrossGLupperprecisiondifferencesretained','Focusgroupweights overlap; no arithmeticclaimthat they sum to.936','No new performance fix/promoteddefault fromthisprofile'])
out=r/'POST-LEDGER-CPU-ATTRIBUTION.json';assert not out.exists();out.write_text(json.dumps(result,indent=2)+'\n');print('PASS current matchedprofile callsites; bothselectedscreens/work/state/files exact; attributiononly')
