from pathlib import Path
import json,re,math,struct,hashlib,sys,csv
root=Path(__file__).resolve().parent;case=root/sys.argv[1]
r=json.loads((case/'RECEIPT.json').read_text());assert r['passed'] and r['native_thread_returned'] and r['observers_closed'] and not r.get('cleanup_error')
pid,tid=r['pid'],r['owner_tid'];text=(case/'logcat.txt').read_text();lines=[line for line in text.splitlines() if re.match(r'^\s*[\d.]+\s+'+str(pid)+r'\s+'+str(tid)+r'\s+I ',line)]
assert any('session mode=performance cpu=Dynarmic renderer=atlas' in x and 'resolution=1' in x for x in text.splitlines())
assert not any('CaraGLES:' in x and 'source=0x' in x for x in text.splitlines())
ends=[121,241,361,481,601,721];windows={};buckets={};times={}
for line in lines:
 if m:=re.search(r'CaraPerf: remap_owner_window end=(\d+) direct=1 rows=(\d+) overflow=0 total_calls=(\d+) total_bytes=(\d+) done=1$',line):
  end,n,c,b=map(int,m.groups());assert end in ends and end not in windows and 0<=n<=128;windows[end]=(n,c,b)
 elif m:=re.search(r'CaraPerf: remap_owner end=(\d+) origin=(\d+) vs_entry=(-?\d+) covers=([01]) src_bpp=(24|32) dst_bpp=(24|32) src_tiled=([01]) dst_tiled=([01]) calls=(\d+) bytes=(\d+)$',line):
  end,origin,entry,covered,sb,db,st,dt,c,b=map(int,m.groups());assert end in ends and 0<=origin<=6 and -1<=entry<=65535 and c>0 and b>0
  key=(origin,entry,covered,sb,db,st,dt);rows=buckets.setdefault(end,{})
  assert key not in rows;rows[key]=(c,b)
 elif m:=re.search(r'CaraPerf: window end=(\d+) clock=100 ',line):times[int(m[1])]=line
assert sorted(windows)==ends and sorted(times)==ends
for end,(n,c,b) in windows.items():
 rows=buckets.get(end,{});assert len(rows)==n and sum(x[0] for x in rows.values())==c and sum(x[1] for x in rows.values())==b
steady=collections=None
aggregate={}
for end in ends[1:]:
 for key,(calls,bytes_) in buckets.get(end,{}).items():
  d=aggregate.setdefault(key,[0,0]);d[0]+=calls;d[1]+=bytes_
assert sum(v[0] for v in aggregate.values())>0
for frame in [120,720]:
 assert (case/f'frame-{frame}.rgba').stat().st_size==768000
 meta=json.loads((case/f'frame-{frame}.json').read_text());assert meta['guest_ticks']>0 and meta['frame']==frame
# Independent actual ELF build IDs: no nearest-symbol assumptions.
symdir=Path('/Volumes/Fast/CaraBuild/cara-slide-main-profile-20261208/remap-direct-symbols')
def build_id(blob):
 sh=struct.unpack_from('<Q',blob,40)[0];ent,count=struct.unpack_from('<HH',blob,58);assert ent==64
 found=[]
 for i in range(count):
  sec=struct.unpack_from('<IIQQQQIIQQ',blob,sh+i*64)
  if sec[1]!=7:continue
  pos,end=sec[4],sec[4]+sec[5]
  while pos+12<=end:
   namesz,descsz,kind=struct.unpack_from('<III',blob,pos);pos+=12;name=blob[pos:pos+namesz];pos+=(namesz+3)&~3;desc=blob[pos:pos+descsz];pos+=(descsz+3)&~3
   if kind==3 and name.rstrip(b'\0')==b'GNU':found.append(desc.hex())
 assert len(found)==1;return found[0]
unstrip=(symdir/'libmain.so').read_bytes();strip=Path('/Volumes/Fast/CaraBuild/cara-slide-main-profile-20261208/remap-direct-atlas/libmain.so').read_bytes()
assert build_id(unstrip)==build_id(strip)
dump=(case/'offcpu-dump.txt').read_text();sample=(case/'offcpu-samples.txt').read_text()
assert 0<(case/'offcpu-dump.txt').stat().st_size<128*1024*1024 and 0<(case/'offcpu-samples.txt').stat().st_size<128*1024*1024
ids=re.findall(r'build_id 0x([0-9a-f]+)\n\s+filename ([^\n]*libmain.so)',dump);assert len(ids)==1 and ids[0][0]==build_id(strip)
identity={'passed':True,'source':'b0f31c860fd3773be090d3a0ea1db460e2c1765e','build_id':build_id(strip),'unstripped_sha256':hashlib.sha256(unstrip).hexdigest(),'stripped_sha256':hashlib.sha256(strip).hexdigest(),'recorded_build_id_verified':True};(case/'SYMBOL-IDENTITY.json').write_text(json.dumps(identity,indent=2)+'\n')
assert 'lost_count: 0' in sample and not re.search(r'lost_count: [1-9]',sample)
# Profile timestamps must lie between the two LCD readbacks.
alltimes=[int(x) for x in re.findall(r'^  time: (\d+)$',sample,re.M)];assert alltimes
captures={}
for line in lines:
 if m:=re.search(r'CaraLCDProof: frame=(120|720) ticks=\d+ bytes=768000$',line):captures[int(m[1])]=float(line.split()[0])
assert set(captures)=={120,720} and min(alltimes)/1e9>captures[120]+.001 and max(alltimes)/1e9<captures[720]-.001
result={'passed':True,'case':case.name,'owner_tid':tid,'native_and_cleanup_PASS':True,'windows':6,'steady_refreshes':600,'steady_remaps':[{'origin':key[0],'vs_entry':key[1],'last_owner_covers':key[2],'source_bpp':key[3],'destination_bpp':key[4],'source_tiled':key[5],'destination_tiled':key[6],'calls':v[0],'bytes':v[1],'calls_per_refresh':v[0]/600,'bytes_per_refresh':v[1]/600} for key,v in aggregate.items()],'recorder_calls_bytes_match_independent_frame_counters':True,'GL_errors':0,'profile_does_not_overlap_LCD_captures':True,'actual_ELF_identity_PASS':True,'sample_lost':0,'limits':'Six full diagnostic windows, not full raw quiet frame coverage. Last owner coverage is not every writer/source identity. Counts and offcore contexts are not isolated GPU time.'}
(case/'DIAGNOSTIC-GATE.json').write_text(json.dumps(result,indent=2)+'\n');print(json.dumps(result,indent=2))
