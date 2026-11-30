"""Descriptive retained attribution only; frozen workloads/adoption stay unchanged."""
from pathlib import Path
import json,re,hashlib,math
Z=Path(__file__).resolve().parent;P=Z/'physical-timing-2';S=Path('/Volumes/Fast/CaraBuild/cara-slide-layout-observer-20261129/source/emulator/src')
H=lambda p:hashlib.sha256(p.read_bytes()).hexdigest()
result=json.loads((P/'TIMING-RESULT.json').read_text());assert result['passed'] and not result['candidate_accepted']
FRAMES=['121','241','361','481','601','721'];SPANS={'primary':['241','361','601'],'full122through721':['241','361','481','601','721']}
BYTES=['guest_index_compare_span_bytes','guest_vertex_copy_bytes','constants_bytes','resize_zero_bytes','clear_bytes','leased_bytes','shared_upload_bytes','feedback_bytes']
cases={};receipts={}
for arm in ['O1','N1','N2','O2']:
 d=P/arm;g=json.loads((P/(arm+'-GATE.json')).read_text());assert g['passed'] and g['source_ready_sha256']==result['source_ready_sha256'];assert H(d/'logcat.txt')==g['log_sha256']
 text=(d/'logcat.txt').read_text();load=list(re.finditer(r'CaraState: request=\d+ operation=2 slot=1 powered=1 frame=0 result=ok',text));assert len(load)==1;post=text[load[0].end():]
 rows={tag:{}for tag in ['draw_phases','staging','reuse']}
 for tag in rows:
  for m in re.finditer(r'CaraPerf: '+tag+r' end=(\d+) ([^\n]*)',post):
   f=m[1]
   if f not in FRAMES:continue
   assert f not in rows[tag];values=dict(re.findall(r'(\w+)=([^ ]+)',m[2]));rows[tag][f]={k:float(v)if k.endswith('_ms')else int(v)for k,v in values.items()};assert all(math.isfinite(v)and v>=0 for v in rows[tag][f].values())
  assert set(rows[tag])==set(FRAMES)
 for f in FRAMES:
  assert 'index_reuse_ms'in rows['draw_phases'][f] and set(BYTES)<=set(rows['staging'][f])
 def span(fs):
  n=120*len(fs)
  return {'refreshes':n,'index_reuse_elapsed_ms_total':sum(rows['draw_phases'][f]['index_reuse_ms']for f in fs),'index_reuse_elapsed_ms_per_refresh':sum(rows['draw_phases'][f]['index_reuse_ms']for f in fs)/n,'broad_prepare_elapsed_ms_per_refresh':sum(rows['reuse'][f]['prep_ms']for f in fs)/n,'materialization_bytes_total':{k:sum(rows['staging'][f][k]for f in fs)for k in BYTES},'materialization_bytes_per_refresh':{k:sum(rows['staging'][f][k]for f in fs)/n for k in BYTES}}
 cases[arm]={'spans':{name:span(fs)for name,fs in SPANS.items()},'all_six_per120_rows':rows}
 receipts[arm]={'log_sha256':H(d/'logcat.txt'),'gate_sha256':H(P/(arm+'-GATE.json'))}
comparisons={}
for scope in SPANS:
 a=[cases[n]['spans'][scope]['index_reuse_elapsed_ms_per_refresh']for n in ['O1','O2']];b=[cases[n]['spans'][scope]['index_reuse_elapsed_ms_per_refresh']for n in ['N1','N2']];mean=lambda a:sum(a)/len(a)
 comparisons[scope]={'OFF_index_reuse_elapsed_ms_per_refresh':a,'ON_index_reuse_elapsed_ms_per_refresh':b,'OFF_mean':mean(a),'ON_mean':mean(b),'saved_OFFminusON':mean(a)-mean(b),'OFF_repeat_spread':abs(a[1]-a[0]),'ON_repeat_spread':abs(b[1]-b[0]),'materialization_bytes_exact_all_four':all(cases[n]['spans'][scope]['materialization_bytes_total']==cases['O1']['spans'][scope]['materialization_bytes_total']for n in ['N1','N2','O2'])}
 assert comparisons[scope]['materialization_bytes_exact_all_four']
r={'status':'RETAINED_DESCRIPTIVE_ATTRIBUTION_NO_NEW_RUNTIME_NO_ADOPTION_CHANGE','frozen_timing_result_sha256':H(P/'TIMING-RESULT.json'),'extractor_sha256':H(Path(__file__)),'candidate_accepted':False,'comparisons':comparisons,'cases':cases,'receipts_sha256':receipts,'source_contract':{'main_android.cpp':{'sha256':H(S/'android/jni/main_android.cpp'),'lines':'staging output915..929; draw_phases931..944 mapsindex_reuse_ms tovertex_reuse_check_seconds'},'frame_timing.h':{'sha256':H(S/'common/frame_timing.h'),'lines':'Scope324..usesstd::chrono::steady_clock; VertexReuseCheck isnotCPU-sampled;~405accumulateswallseconds'},'gl_rasterizer.cpp':{'sha256':H(S/'video_core/renderer_opengl/gl_rasterizer.cpp'),'lines':'VertexReuseCheck scopes1768,1855,1968 coverboundedpoolsearch/input+indexchecksANDmissowned-shadowassignments'}},'availability':{'index_reuse_wall':'AVAILABLE existingdraw_phases.index_reuse_ms, nestedelapsed(notexclusiveCPU/notmemcmp-only)','index_reuse_cpu':'NOT_EXPOSED inretainedlogs: CPUphase samplingdoesnotincludeVertexReuseCheck; cannotderivefromgraphicsCPU/wall','snapshot_copy_clear_zero_bytes':'AVAILABLEstagingguest_vertex_copy_bytes/constants_bytes/resize_zero_bytes/clear_bytes; exactallfour preserved','snapshot_copy_clear_zero_time':'NOT_SEPARATELY_EXPOSED; prep_ms isbroaderelapsedandmustnotberelabeledsnapshot-only','guest_index_compare_span_bytes':'Existinglogicalspan count retained unchanged; notactualDRAMtraffic oractualshortenedmemcmp-bytecounter'},'limits':['Samefixedprimary241/361/601 andfull241/361/481/601/721, nomainresult/window/casechanges. Allsixrawrowsretainedincludingexcludedcompilephases.','index_reuse_ms includespoolsearch/indexchecks/owned-shadowcopies, socannotisolatecostofmemcmp-onlyorattributeanyelapsedchange solelytozero-tail.','No newprofiles/counters/native/drivercalls; adoptionstillFAILED andcandidateOFF.','No end-to-endCPUgain fromlogicalbytesalone; wallandCPUdifferandothercategoriesdrifted.']}
f=Z/'RETAINED-COMPARISON-ATTRIBUTION.json';assert not f.exists();f.write_text(json.dumps(r,indent=2)+'\n');print(json.dumps(comparisons,indent=2));print('JSONSHA',H(f))
