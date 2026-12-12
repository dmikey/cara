import argparse,collections,json,xml.etree.ElementTree as E
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('--samples',type=Path,required=True);p.add_argument('--pid',type=int,required=True);p.add_argument('--start-ns',type=int);p.add_argument('--end-ns',type=int);p.add_argument('--output',type=Path,required=True);a=p.parse_args()
assert a.samples.stat().st_size<=64*2**20
root=E.parse(a.samples).getroot();ids={x.attrib['id']:x for x in root.iter() if 'id' in x.attrib}
def res(e):
 while e is not None and 'ref' in e.attrib:e=ids[e.attrib['ref']]
 return e
def val(e):
 e=res(e);return (e.text or '').strip() if e is not None else ''
def numeric(e):return int(val(e))
leaf=collections.Counter();inclusive=collections.Counter();modules=collections.Counter();categories=collections.Counter();threads={};states=collections.Counter();cores=collections.Counter();total=0;count=0;unresolved=0;allrows=0;min_time=None;max_time=None
for node in root.findall('node'):
 schema=node.find('schema');columns=[x.findtext('mnemonic') for x in schema] if schema is not None else []
 if schema is None or schema.attrib.get('name')!='time-profile':continue
 for row in node.findall('row'):
  allrows+=1;assert allrows<=1000000
  cells=dict(zip(columns,row));proc=res(cells['process']);pid=numeric(proc.find('pid'))
  if pid!=a.pid:continue
  ns=numeric(cells['time'])
  if a.start_ns is not None and ns<a.start_ns:continue
  if a.end_ns is not None and ns>=a.end_ns:continue
  state=val(cells['thread-state']);states[state]+=1
  if state!='Running':continue
  w=numeric(cells['weight']);assert 0<w<=1000000000
  thread=res(cells['thread']);tid=numeric(thread.find('tid'));name=thread.attrib.get('fmt','')
  stack=res(cells['stack']);frames=[res(x) for x in stack.findall('frame')];names=[x.attrib.get('name','<unresolved>') for x in frames]
  if not names:unresolved+=1;names=['<unresolved>']
  first=frames[0] if frames else None;binary=res(first.find('binary')) if first is not None else None;module=binary.attrib.get('name','<unknown>') if binary is not None else '<unknown>'
  leaf[(module,names[0])]+=w;modules[module]+=w
  for n in set(names):inclusive[n]+=w
  text='\n'.join(names)
  if any(x in text for x in ['IOGPUResourceCreate','newTextureWithDescriptor','newBufferWithLength:','newBufferWithBytes:']):cat='resource_creation'
  elif any(x in text for x in ['IOGPUResourceDestroy','IOGPUResourceRelease']):cat='resource_release'
  elif any(x in text for x in ['RenderPassDescriptor','RenderPassColorAttachmentDescriptor','RenderPassDepthAttachmentDescriptor','RenderPassStencilAttachmentDescriptor']):cat='render_pass_descriptors'
  elif any(x in text for x in ['IOGPUCommandQueueSubmitCommandBuffers','_submitCommandBuffers','_submitAvailableCommandBuffers']):cat='command_submission'
  elif any(x in text for x in ['ImmutableVertexTexture','CaptureMetalRawIndices','CapturePicaMetalPackedInputs','CapturePicaMetalRaw','ValidateNativeMetalDrawSnapshot']):cat='vertex_capture_and_equality'
  elif any(x in text for x in ['MetalGuestAuthority','MetalSurfaceWriter','PicaMetalSubmissionQueue::Retire','PicaMetalNativeDrawLane::PublishPending','InvalidateDecodedTextures','InvalidateAttachments']):cat='authority_and_retirement'
  elif any(x in module for x in ['AGXMetal','Metal','IOGPU','AppleMetalOpenGLRenderer','GLEngine']):cat='driver_other'
  elif any(x in text for x in ['EncodeUploadedDraw','EncodeDraw(','UploadDraw','MakeDrawUploads','EncodeGroupedMetalDraw']):cat='draw_preparation_other'
  elif 'PicaMetalNativeBindings::Prepare' in text:cat='material_preparation_other'
  elif 'Pica::CommandProcessor::' in text:cat='guest_gpu_commands_other'
  elif any(x in text for x in ['Dynarmic','ARM_Dynarmic']):cat='guest_jit_and_callbacks_other'
  else:cat='other_or_unattributed'
  categories[cat]+=w;cores[res(cells['core']).attrib.get('fmt',val(cells['core']))]+=w
  tr=threads.setdefault(str(tid),{'name':name,'sample_count':0,'sample_weight_ns':0,'categories':collections.Counter()});tr['sample_count']+=1;tr['sample_weight_ns']+=w;tr['categories'][cat]+=w
  total+=w;count+=1;min_time=ns if min_time is None else min(min_time,ns);max_time=ns if max_time is None else max(max_time,ns)
assert count>0 and sum(categories.values())==total and sum(t['sample_weight_ns'] for t in threads.values())==total
out={'passed':True,'pid':a.pid,'scope':'Timer-based running-thread CPU sample weights, not measured individual CPU durations or GPU time. Kernel stacks requested; actual model and resolved native-process kernel frames must be separately validated by the strict trace gate. Kernel-entry sample weights do not measure syscall duration. Statistical aliasing/unresolved stacks possible. Categories mutually exclusive by documented precedence; inclusive symbol weights NOT additive. No rawenvironment or sourcepaths included.','window':{'start_ns':a.start_ns,'end_ns':a.end_ns,'exact_guest_roi':a.start_ns is not None and a.end_ns is not None,'first_selected_sample_ns':min_time,'last_selected_sample_ns':max_time},'sample_count':count,'sample_weight_ns':total,'thread_states':dict(states),'unresolved_empty_stacks':unresolved,'exclusive_categories':dict(categories),'leaf_modules':dict(modules),'core_weights':dict(cores),'threads':threads,'leaf_symbols':[{'module':m,'symbol':s,'weight_ns':w} for (m,s),w in leaf.most_common(50)],'inclusive_symbols':[{'symbol':s,'weight_ns':w} for s,w in inclusive.most_common(100)]}
a.output.write_text(json.dumps(out,indent=2)+'\n');print('PASS CPU sample weights:',count,'samples;',len(threads),'threads; exactROI',out['window']['exact_guest_roi'])
