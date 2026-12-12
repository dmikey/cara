import collections,hashlib,json,xml.etree.ElementTree as E
from pathlib import Path
r=Path('/Volumes/Fast/GPT/cara-m1-private-byte-output-20261209/artifacts/m1-current-warm-cpu-profile-20261211')
def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()
results={}
for case in ['M1','G1']:
 p=r/'runtime-attempt-1'/case;gate=json.loads((p/'FINAL-TRACE-GATE.json').read_text());assert gate['passed'] is True;f=p/'samples.xml';assert sha(f)==gate['samples_sha256'] and f.stat().st_size<=64*2**20
 root=E.parse(f).getroot();ids={e.attrib['id']:e for e in root.iter() if 'id' in e.attrib}
 def res(e):
  for _ in range(8):
   if e is None or 'ref' not in e.attrib:return e
   e=ids[e.attrib['ref']]
  raise AssertionError('reference chain')
 def number(e):return int((res(e).text or '').strip())
 cats=collections.Counter();inner=collections.Counter();origins=collections.Counter();appcounts=collections.Counter();drivers=collections.Counter();threadcats=collections.defaultdict(collections.Counter);stacks=collections.Counter();alln=0;kn=0
 for node in root.findall('node'):
  sch=node.find('schema')
  if sch is None or sch.attrib.get('name')!='time-profile':continue
  columns=[x.findtext('mnemonic') for x in sch]
  for row in node.findall('row'):
   c=dict(zip(columns,row));proc=res(c['process'])
   if number(proc.find('pid'))!=gate['native_pid']:continue
   ns=number(c['time'])
   if not(gate['marker_times_ns']['2400']<=ns<gate['marker_times_ns']['2800']):continue
   if (res(c['thread-state']).text or '').strip()!='Running':continue
   alln+=1;frames=[];kern=[]
   for e in res(c['stack']).findall('frame'):
    e=res(e);b=res(e.find('binary'));m=b.attrib.get('name','') if b is not None else '';path=b.attrib.get('path','') if b is not None else '';name=e.attrib.get('name','')
    genuine=(m in ('kernel','mach_kernel') or m.startswith('kernel.release')) and path.startswith(('/System/Library/Kernels/','/System/Library/KernelCollections/')) and name and name not in ('???','<redacted>','<unknown>','Unknown','unknown') and not name.startswith(('0x','<unresolved>'))
    frames.append((m,name,genuine));
    if genuine:kern.append(name)
   if not kern:continue
   kn+=1;text='\n'.join(n for m,n,k in frames);kt='\n'.join(kern)
   if any(s in text for s in ['IOGPUResourceCreate','newBufferWith','newTextureWithDescriptor','newResourceWith','IOGPUResourceDestroy','IOGPUResourceRelease']):cat='resource_create_or_release'
   elif any(s in text for s in ['IOGPUCommandQueueSubmit','_submitCommandBuffers','_submitAvailableCommandBuffers']):cat='command_submission'
   elif any(s in kt for s in ['IOUnifiedAddressTranslator','IOGeneralMemoryDescriptor::wireVirtual','IOGeneralMemoryDescriptor::prepare','pmap_iommu']):cat='memory_wire_map_unmap_other'
   elif any(s in text for s in ['IOConnectCall','IOGPU','AGX','IOCommandGate','IOSharedDataQueue','IODataQueue']):cat='other_gpu_iokit'
   elif any(s in kt for s in ['mach_msg','semaphore','thread_wakeup','assert_wait','psynch','bsdthread']):cat='generic_mach_sync'
   elif any(s in kt for s in ['vm_','pmap','kalloc','IOMalloc','zone_','zalloc']):cat='generic_memory_vm'
   else:cat='other_kernel'
   t=res(c['thread']);tid=number(t.find('tid'));role='owner' if tid==gate['owner_thread_id'] else 'other_thread'
   name=t.attrib.get('fmt','');cats[cat]+=1;threadcats[(tid,name,role)][cat]+=1
   # Exclusive stack group, so counts reconcile; no inclusive summation or durations.
   user=[(m,n) for m,n,k in frames if not k and not (m.startswith(('kernel','com.apple.iokit.','com.apple.AGX')) or not m)]
   origin=next(((m,n) for m,n in user if m in ['cara-metal-rom','cara']),None)
   first=user[0] if user else None
   driver=next(((m,n) for m,n in user if m in ['IOGPU','Metal','AGXMetal13_3','AppleMetalOpenGLRenderer','GLEngine']),None)
   appcounts[(role,origin[1] if origin else '<no synchronous app caller>')]+=1
   drivers[(role,driver[1] if driver else '<none resolved>')]+=1
   if any(s in kt for s in ['IOUnifiedAddressTranslator','IOGeneralMemoryDescriptor::wireVirtual','IOGeneralMemoryDescriptor::prepare','pmap_iommu']):inside='wire_map_unmap'
   elif any(s in kt for s in ['kalloc','zalloc','IOMalloc','pmap','vm_']):inside='allocation_or_vm_other'
   elif any(s in kt for s in ['mach_msg','semaphore','assert_wait','thread_wakeup','psynch']):inside='mach_sync_other'
   else:inside='kernel_other'
   if '_submitAvailableCommandBuffers' in text and '_dispatch_' in text and origin is None:route='async_MTL_submission_worker'
   elif cat=='command_submission':route='synchronous_submission'
   elif cat=='resource_create_or_release':route='resource_creation_release'
   else:route='other'
   inner[(role,cat,inside)]+=1;origins[(role,route,'compute' if 'processCompute' in text else 'render' if 'processRender' in text else 'neither_resolved')]+=1
   stack=tuple((m,n) for m,n,k in frames)
   stacks[(cat,tid,name,role,json.dumps(first),json.dumps(origin),stack)]+=1
 assert alln==gate['roi_sample_count'] and kn==gate['usable_native_kernel_samples'] and sum(cats.values())==kn
 results[case]={'native_pid':gate['native_pid'],'raw_samples_sha256':sha(f),'gate_sha256':sha(p/'FINAL-TRACE-GATE.json'),'all_running_samples':alln,'genuine_kernel_samples':kn,'exclusive_kernel_families':dict(cats),'exclusive_inner_family':[{'role':k[0],'outer_family':k[1],'inner_family':k[2],'samples':v} for k,v in inner.most_common()],'exclusive_origins':[{'role':k[0],'route':k[1],'gpu_command_kind':k[2],'samples':v} for k,v in origins.most_common()],'nearest_application_callers':[{'role':k[0],'symbol':k[1],'samples':v} for k,v in appcounts.most_common()],'nearest_user_driver_callers':[{'role':k[0],'symbol':k[1],'samples':v} for k,v in drivers.most_common()],'threads':[{'tid':tid,'name':name,'role':role,'samples':sum(v.values()),'exclusive_families':dict(v)} for (tid,name,role),v in threadcats.items()],'top_exclusive_stacks':[{'family':k[0],'tid':k[1],'thread_name':k[2],'role':k[3],'first_user_frame':json.loads(k[4]),'nearest_app_frame':json.loads(k[5]),'samples':v,'frames':[{'module':m,'symbol':n} for m,n in k[6]]} for k,v in stacks.most_common(45)]}
 print(case,alln,kn,dict(cats));print([(t['tid'],t['name'],t['role'],t['samples']) for t in results[case]['threads']])
out={'passed':True,'scope':'Offline exact existing own-PID Running samples, warm refresh boundaries 2400..2800. Genuine kernel name plus system kernel provenance required. Exclusive family precedence resource create/release, submit, wire/map, other GPU/IOKit, generic Mach sync, generic VM, other. Sample incidence is neither measured CPU/API duration nor GPU occupancy; frames may be unresolved. Inclusive frames are never added. The first-user-frame heuristic excludes known kernel and IOGPU/AGX kernel-extension modules, but is not universal user-mode provenance; nearest application symbols are reported separately. No new native, no quiet benefit claim.','cases':results}
(r/'KERNEL-CALLER-ATTRIBUTION.json').write_text(json.dumps(out,indent=2)+'\n')
