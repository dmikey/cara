from pathlib import Path
import json,re,sys,hashlib
p=Path('/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-slide-canonical-cpu-guarded-20261211');case=p/'CP2'
r=json.loads((case/'RECEIPT.json').read_text());assert r['passed'] and r['native_thread_returned'] and r['observers_closed'] and not r.get('cleanup_error')
text=(case/'logcat.txt').read_text();pid,tid=r['pid'],r['owner_tid']
lines=[x for x in text.splitlines() if re.match(r'^\s*[\d.]+\s+'+str(pid)+r'\s+'+str(tid)+r'\s+I ',x)]
assert any('session mode=performance cpu=Dynarmic renderer=atlas' in x and 'resolution=1' in x for x in text.splitlines())
assert not any('CaraGLES:' in x and 'source=0x' in x for x in text.splitlines())
windows={}
for x in lines:
 m=re.search(r'remap_owner_window end=(\d+) direct=1 rows=(\d+) overflow=0 total_calls=(\d+) total_bytes=(\d+) done=1$',x)
 if m:
  e,n,c,b=map(int,m.groups());assert e not in windows;windows[e]={'calls':c,'bytes':b}
assert sorted(windows)==[121,241,361,481,601,721]
d=json.loads((case/'remap-layout.json').read_text());assert d['schema']==1
for k in ['creation_count','remap_calls','remap_bytes','remap_dropped','ties_seen','ties_dropped']:
 assert type(d[k]) is int and d[k]>=0
assert d['remap_dropped']==d['ties_dropped']==0,'Metadata overflow; retain native receipt but stop causal selection analysis'
for rows in ['remaps','ties']:
 assert type(d[rows]) is list and len(d[rows])<=2048
 keys=set()
 for row in d[rows]:
  for name,n in [('a',13),('b',13),('query',13),('extra',8)]:
   assert len(row[name])==n and all(type(x) is int and 0<=x<2**64 for x in row[name])
  key=tuple(tuple(row[x]) for x in ['a','b','query','extra']);assert key not in keys;keys.add(key)
  assert row['calls']>0 and row['bytes']>=0 and 0<row['first']<=row['last'] and 0<=row['first_frame']<=row['last_frame']<=721
  assert row['a'][0]<=d['creation_count'] and row['b'][0]<=d['creation_count']
  if rows=='remaps':
   assert row['a'][0]>0 and row['b'][0]>0 and row['a'][0]!=row['b'][0]
   begin,end,origin,entry,own_begin,own_end,can_subrect,valid=row['extra']
   assert begin<end and origin<=6 and entry<=65536 and can_subrect in [0,1] and valid in [0,1]
   assert row['query'][1]==begin and row['query'][2]==end
   assert row['bytes']==row['calls']*(end-begin)
assert sum(x['calls'] for x in d['remaps'])==d['remap_calls']
assert sum(x['bytes'] for x in d['remaps'])==d['remap_bytes']
assert sum(x['calls'] for x in d['ties'])==d['ties_seen']
# Whole-session totals must close against the independent six frame windows.
assert d['remap_calls']==sum(x['calls'] for x in windows.values())
assert d['remap_bytes']==sum(x['bytes'] for x in windows.values())
for frame in [120,720]:
 assert (case/f'frame-{frame}.rgba').stat().st_size==768000
 meta=json.loads((case/f'frame-{frame}.json').read_text());assert meta['frame']==frame and meta['guest_ticks']>0
result={'passed':True,'case':case.name,'native_GL_cleanup_PASS':True,'metadata_no_overflow':True,'independent_remap_call_byte_closure':True,'remap_calls':d['remap_calls'],'remap_bytes':d['remap_bytes'],'unique_remap_keys':len(d['remaps']),'unique_tie_keys':len(d['ties']),'creation_count':d['creation_count'],'physical_work_is_diagnostic_not_quiet_timing':True,'raw_sha256':hashlib.sha256((case/'remap-layout.json').read_bytes()).hexdigest()}
(case/'LAYOUT-GATE.json').write_text(json.dumps(result,indent=2)+'\n');print(json.dumps(result,indent=2))

# Exact original-work comparison excludes timing fields, not required work.
baseline=Path('/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-slide-main-profile-20261208/R12')
def rows(folder,tag,fields=None):
 out={};receipt=json.loads((folder/'RECEIPT.json').read_text())
 for line in (folder/'logcat.txt').read_text().splitlines():
  if not re.match(r'^\s*[\d.]+\s+'+str(receipt['pid'])+r'\s+'+str(receipt['owner_tid'])+r'\s+I ',line):continue
  m=re.search(r'CaraPerf: '+tag+r' end=(\d+) (.*)',line)
  if m:
   end=int(m[1]);assert end not in out;d=dict(re.findall(r'(\w+)=([^ ]+)',m[2]));out[end]={k:v for k,v in d.items() if not k.endswith('_ms') and (fields is None or k in fields)}
 assert sorted(out)==[121,241,361,481,601,721]
 return out
for f in [120,720]:
 for ext in ['json','rgba']:assert (case/f'frame-{f}.{ext}').read_bytes()==(baseline/f'frame-{f}.{ext}').read_bytes(),'LCD'+str(f)+ext
for directory in ['nand','sdmc','sysdata']:assert json.loads((case/f'guest-files-{directory}.json').read_text())==json.loads((baseline/f'guest-files-{directory}.json').read_text()),directory
for tag in ['staging','lut_phases','lut_sources','lit_index','work','reuse']:assert rows(case,tag)==rows(baseline,tag),tag
assert rows(case,'window',{'clock','draws'})==rows(baseline,'window',{'clock','draws'})
steady=rows(case,'remap_owner_window')
assert sum(int(steady[e]['total_calls']) for e in [241,361,481,601,721])==1800
assert sum(int(steady[e]['total_bytes']) for e in [241,361,481,601,721])==117964800
receipt=json.loads((case/'RECEIPT.json').read_text())
assert receipt['original_private_root_restored'] and not receipt.get('forced_host_cleanup')
text=(case/'logcat.txt').read_text()
assert not re.search(r'CaraGLES:.*(?:type=0x824c|type=0x824e)',text,re.I)
gate={'passed':True,'samebinary_R12_selected_both_LCD_raw_metadata_ticks_exact':True,'guest_files_exact':True,'logged_required_work_exact':True,'steady_remaps':1800,'steady_remap_bytes':117964800,'canonical_backing_actual':True,'private_original_root_restored':True,'scope':'Diagnostic correctness only; profiler completeness and overlap require separate gate.'}
(case/'CORRECTNESS-GATE.json').write_text(json.dumps(gate,indent=2)+'\n');print(json.dumps(gate,indent=2))
