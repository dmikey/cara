"""One bounded physical M4 normalboot case; no automatic native retry."""
from pathlib import Path
import csv,datetime,hashlib,json,math,os,re,statistics,subprocess,sys,time
ROOT=Path('/Volumes/Fast/GPT/cara-m1-private-byte-output-20261209/artifacts/m4-restored-renderer-bundle-20261211')
label=sys.argv[1];assert label in ('oracle','gles-a','serial-a','off-a','on-a','on-b','off-b','serial-b','gles-b');diag=label=='oracle';metal=not label.startswith('gles');enabled=metal and not label.startswith('serial');equality=label in ('oracle','on-a','on-b');case='restored-bundle-v1-'+label;run=ROOT/(label+'-attempt-1');run.mkdir();bundle='com.dmikey.cara.m4transfer';device='00008132-000439E62E99001C';folder='Documents/metal-compat-'+case;rom="Luigi's Mansion - Dark Moon (USA) (En,Fr,Es).3ds";env=dict(os.environ,DEVELOPER_DIR='/Volumes/Fast/Applications/Xcode.app/Contents/Developer');domain=['--domain-type','appDataContainer','--domain-identifier',bundle];owned=None;result={'passed':False,'label':label,'scope':'Physical M4 FastInterp normalboot title/introduction/Gadd lab, not Gate traversal. Fresh local per-case cache; private driver cache unknown. Explicit UIKit process cleanup after core completion. No JIT or public app changes.'}
def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()
def cli(tag,*args,timeout=20):
 dest=run/(tag+'.json');cmd=['/usr/bin/xcrun','devicectl','-q','-t',str(timeout),'device',*args[:2],'--device',device,'--json-output',str(dest),*args[2:]]
 with (run/(tag+'.log')).open('xb') as log:subprocess.run(cmd,env=env,stdout=log,stderr=subprocess.STDOUT,check=True,timeout=timeout+10)
 return json.loads(dest.read_text())['result']
def processes(tag):return [(x['processIdentifier'],x['executable']) for x in cli(tag,'info','processes')['runningProcesses'] if re.search(r'/Cara[^/]*\.app/cara-ios$',x.get('executable',''))]
def files(tag):return cli(tag,'info','files',*domain,'--subdirectory',folder,'--no-recurse')['files']
def stat(values):
 s=sorted(values);return {'mean_ms':statistics.mean(s),'p50_ms':statistics.median(s),'p99_ms':s[math.ceil(.99*len(s))-1],'worst_ms':s[-1]}
try:
 sign=json.loads((ROOT/'SIGN-GATE.json').read_text());assert sign['passed'] and sha(Path(sign['app'])/'cara-ios')==sign['signed_binary_sha256'];assert not cli('lock','info','lockState')['passcodeRequired']
 apps=cli('apps','info','apps')['apps'];app=next(x for x in apps if x.get('bundleIdentifier')==bundle);assert app['bundleVersion']=='1211.7';appurl=app['url'];pre=processes('before')
 for pid,executable in pre:
  assert executable==appurl+'cara-ios','Unrelated Cara left untouched'
  cli('authorized-preflight-stop-'+str(pid),'process','terminate','--pid',str(pid))
 result['authorized_private_preflight_stops']=[p for p,e in pre]
 assert not processes('before-confirm')
 docs=cli('documents','info','files',*domain,'--subdirectory','Documents','--no-recurse')['files'];assert any(x['name']==rom and x['metadata']['size']==1073741824 for x in docs);assert not any(x['name']=='metal-compat-'+case for x in docs)
 stage=run/'staging';config=Path('/Volumes/Fast/CaraBuild/cara-m1-restoration-verified-20261202/console-config-comparability/authentic-G1-console-config');assert sha(config)=='4a485a0ee58ba7998267b3e510300c2d19037addea47a9a07d5eb3f170155134';dst=stage/'nand/data/00000000000000000000000000000000/sysdata/00010017/00000000/config';dst.parent.mkdir(parents=True);dst.write_bytes(config.read_bytes());cli('stage-config','copy','to',*domain,'--source',str(stage),'--destination',folder,timeout=30)
 settings={'CARA_PRIVATE_IOS_METAL_ONLY':str(int(metal)),'CARA_METAL_COMPAT_CASE':case,'CARA_METAL_FRAME_COST':str(int(diag)),'CARA_METAL_EARLY_PROFILE':str(int(diag)),'CARA_METAL_PIPELINE_LEARNING':'0','CARA_METAL_PACK_UPLOAD_RANGES':'1','CARA_METAL_LINKED_CONTRACT_CACHE_24':'1','CARA_METAL_REUSE_FRAGMENT_TRANSLATION':'0','CARA_METAL_REUSE_QUERY_PROOF_GRAPHS':'0','CARA_METAL_VERIFY_QUERY_PROOF_GRAPHS':'0','CARA_METAL_QUEUE_WAIT_TIMELINE':str(int(diag)),'CARA_METAL_LINEAR_COLOR_BYTES_ONLY':'1','CARA_METAL_PARALLEL_MSL_EMIT':'1','CARA_METAL_OVERLAP_LCD_VALIDATION':'0','CARA_METAL_CACHE_COMPLETED_WRITERS':'0','CARA_METAL_VERIFY_COMPLETED_WRITERS':'0','CARA_METAL_VERTEX_TEMPORARIES':'0','CARA_METAL_PARALLEL_PARSE':str(int(enabled)),'CARA_METAL_VERIFY_PARALLEL_PARSE':'0','CARA_METAL_EXACT_TEXTURE_EQUALITY':'0','CARA_METAL_VERIFY_TEXTURE_EQUALITY':'0','CARA_METAL_GATHER_RESOLVED_ROWS':str(int(equality)),'CARA_METAL_GATHER_SHARED_RESOLVED_ROWS':str(int(equality)),'CARA_METAL_NATIVE_PUBLISH_LEDGER':str(int(equality)),'CARA_METAL_FUSE_COLOR_IMPORT_DRAW':str(int(equality)),'CARA_METAL_DEFER_PRIVATE_IMPORT_CACHE_LOOKUP':str(int(equality)),'CARA_METAL_KEEP_IMPORT_FOR_PROVEN_DEPTH_CLEAR':str(int(equality)),'CARA_METAL_REUSE_PUBLICATION_COVERAGE':str(int(equality)),'CARA_METAL_VERIFY_PARALLEL_MSL':'0','CARA_METAL_LATE_OWNER_TRACE':str(int(diag)),'CARA_METAL_VERTEX_FALLBACK':'0','CARA_WORKER_INTERACTIVE_QOS':'0','CARA_CPU_BACKEND':'fastinterp','CARA_PROFILE_GUEST_CPU_PERCENT':'100','CARA_ADAPTIVE_GUEST_CPU':'0','CARA_MAX_SPEED_PERCENT':'100','CARA_PACED_BENCHMARK':'1','CARA_BENCHMARK_AUDIO':'1','CARA_BENCHMARK_INPUT_LOCK':'1','CARA_BENCHMARK_CAPTURE':'1','CARA_TEST_KEEP_AWAKE':'1','CARA_AUDIO_DIAGNOSTICS':'1','CARA_REFRESH_TIMING':'1','CARA_BENCHMARK_FRAMES':'3000','CARA_TIMING_WINDOW_FRAMES':'120','CARA_HOST_CPU_TIMING':'1','CARA_PROFILE_NO_ADAPTIVE_PRESENTATION':'1','CARA_METAL_PARITY_START':'2399','CARA_METAL_PARITY_COUNT':'1','CARA_GLES_PARITY_START':'2399','CARA_GLES_PARITY_COUNT':'1','CARA_TEST_PRESS_A_FRAMES':','.join(map(str,range(60,2851,150)))}
 (run/'PLAN.json').write_text(json.dumps({'environment':settings,'binary':sign['signed_binary_sha256'],'config':sha(config),'captures':[2399,3000],'bound_seconds':240,'frames':3000,'inputs':'nineteen A presses at 60..2760 step150, six refreshes each','source_revision':json.loads((ROOT/'SOURCE-READY.json').read_text())['revision']},indent=2)+'\n')
 p=cli('launch','process','launch','--environment-variables',json.dumps(settings),bundle,'--','-rom',rom,'-metalSupersampling','NO','-losslessScreenScale','0','-playMode','performance','-adaptiveFrameSkipEnabled','NO',timeout=25)['process'];owned=(p['processIdentifier'],p['executable']);assert p['executable']==appurl+'cara-ios';result['pid']=owned[0]
 needed={'benchmark-completion.json','benchmark-status.json','frame-timing.json','refresh-timing.csv','runtime-status.json','audio-status.json','emulator.log', 'metal-benchmark-frame.json' if metal else 'benchmark-frame.json','metal-benchmark-frame.bgra' if metal else 'benchmark-frame.rgba'}
 if diag:needed|={'metal-binding-profile.csv','metal-refresh-cost.csv'}
 start=time.monotonic()
 for i in range(81):
  assert time.monotonic()-start<240,'Active replay bound exceeded';assert processes('poll-'+str(i))==[owned],'Owned app disappeared or another Cara appeared'
  present={x['name'] for x in files('files-'+str(i)) if x['metadata'].get('size',0)>0}
  if needed<=present:break
  time.sleep(3)
 else:raise RuntimeError('Exports missing')
 cli('export','copy','from',*domain,'--source',folder,'--destination',str(run/'guest'),timeout=65)
 g=run/'guest';completion=json.loads((g/'benchmark-completion.json').read_text());assert completion=={'core_shutdown_complete':True,'frames':3000,'target_frames':3000};state=json.loads((g/'benchmark-status.json').read_text());result['status']=state;assert state['result_code']==0 and state['frames']==state['target_frames']==3000;assert state['cpu_backend']=='fastinterp' and not state['jit'] and state['guest_cpu_percent']==100 and not state['adaptive_guest_cpu'];assert state['gpu_backend']==('native_metal' if metal else 'native_gles3') and state['eagl_context_created']==(not metal);assert state['internal_resolution_scale']==1 and not state['cpu_vertex_draws'];assert state['paused_seconds']==0 and state['host_presentation_coalesced']==0 and state['maximum_speed_percent']==100 and state['paced'];assert not json.loads((g/'audio-status.json').read_text())['muted']
 windows=json.loads((g/'frame-timing.json').read_text())['windows'];assert [x['end_frame'] for x in windows]==list(range(120,3001,120));assert all(x['host_cpu_timing'] for x in windows);result['window_ledger']=[[x.get(k) for k in ('guest_ticks','guest_core_ticks','pica_command_lists','pica_draw_requests','top_buffer_swaps')] for x in windows]
 rows=list(csv.DictReader((g/'refresh-timing.csv').open()));pairs=[(int(x['refresh']),int(x['elapsed_ns'])/1e6) for x in rows];assert [f for f,t in pairs]==list(range(1,3001));result['timing']={}
 for first,last in ((1,3000),(1,600),(601,1200),(2401,2760)):
  chosen=[(f,t) for f,t in pairs if first<=f<=last];v=stat([t for f,t in chosen]);v['worst_refresh']=max(chosen,key=lambda x:x[1])[0];ww=[x for x in windows if first<=x['end_frame']-x['frames']+1 and x['end_frame']<=last];assert sum(x['frames'] for x in ww)==last-first+1
  v['owner_cpu_ms_per_refresh']=sum(x['emulation_thread_cpu_ms_per_frame']*x['frames'] for x in ww)/(last-first+1);v['process_cpu_ms_per_refresh']=sum(x['process_cpu_ms_per_frame']*x['frames'] for x in ww)/(last-first+1);result['timing'][str(first)+'-'+str(last)]=v
 rolls=[(sum(t for f,t in pairs[i:i+120])/120,i+1,i+120) for i in range(2881)];m=max(rolls);result['slowest_rolling120']={'mean_ms':m[0],'first_refresh':m[1],'last_refresh':m[2]}
 if diag:
  profile={x['phase']:int(x['calls']) for x in csv.DictReader((g/'metal-binding-profile.csv').open())};result['linear_bytes']={k:profile[k] for k in ('display_linear_buffer_only','display_linear_texture_bytes_avoided')};assert all(v>0 for v in result['linear_bytes'].values());result['whole_work']={k:profile[k] for k in ('published_draws','native_present','native_transfer','texture_copy_commands','vertex_fallback_draws','lut_refresh','raw_index_draws','raw_index_vertices','draw_group_submits')}
 if diag:
  log=(g/'emulator.log').read_text();assert 'LATE_METAL_TRACE_CAP' not in log
  trace=[x for x in log.splitlines() if 'LATE_METAL tag=' in x];assert trace,'Late trace had no observed owner spans';result['late_trace_rows']=len(trace)
  proof=re.findall(r'PARALLEL_MSL_PROOF parallel=(true|false) equal=(true|false)',log);result['parallel_msl_proof']={'requests':len(proof),'parallel':sum(a=='true' for a,b in proof),'equal':sum(b=='true' for a,b in proof)}
  assert not proof
  info=json.loads((g/'metal-queue-waits-info.json').read_text());assert info['dropped']==0
 if diag:
  events=[]
  for line in log.splitlines():
   if 'LATE_METAL tag=' in line:
    event=dict(re.findall(r'(\w+)=([^ ]+)',line.split('LATE_METAL ',1)[1]));events.append(event)
  checks=[e for e in events if e['tag']=='lcd.validate'];lcds=[e for e in events if e['tag']=='lcd.present'];assert checks and lcds
  overlap_observed=any(float(p['start'])<=float(e['start']) and float(e['end'])<=float(p['end']) for e in checks for p in lcds if e['frame']==p['frame']);result['lcd_overlap_observed']=overlap_observed;assert not overlap_observed
  assert 'VERTEX_TEMPORARIES active=true' not in log
  proofs=re.findall(r'PARALLEL_PARSE_PROOF parallel=(true|false) equal=(true|false)',log)
  result['parse_proof']={'requests':len(proofs),'parallel':sum(a=='true' for a,b in proofs),'equal':sum(b=='true' for a,b in proofs)}
  assert not proofs
 if diag:
  result['bundle_witness']={k:profile[k] for k in ('color_import_fused','color_import_proven_clear','resolve_row_gather_plans','resolve_row_gather_copies','resolve_row_gather_dispatches','native_publish_batches','native_publish_status_calls_saved')}
  assert result['bundle_witness']['color_import_fused']>0 and result['bundle_witness']['resolve_row_gather_plans']>0 and result['bundle_witness']['native_publish_batches']>0 and result['bundle_witness']['native_publish_status_calls_saved']>0
  assert 'Metal fused original color import into first draw command' in log
 else:
  result['bundle_witness']={'requested':bool(equality),'counter_observer':False}
 result['passed']=True;print(json.dumps({'label':label,'passed':True,'timing':result['timing'],'linear_bytes':result.get('linear_bytes')},indent=2),flush=True)
except BaseException as e:result['failure']=repr(e);raise
finally:
 try:
  if owned and owned in processes('cleanup-check'):cli('stop-owned','process','terminate','--pid',str(owned[0]));result['ui_process_explicitly_terminated']=True
  if owned:assert owned not in processes('cleanup-confirm')
 except BaseException as e:result['passed']=False;result['cleanup_failure']=repr(e);raise
 finally:(run/'RESULT.json').write_text(json.dumps(result,indent=2)+'\n')
