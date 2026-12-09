from pathlib import Path
import json,re,hashlib
p=Path(__file__).resolve().parent
result={'passed':False,'cases':['R7','R8'],'comparison':'same binary, immutable seed/cache, no input; four raw both-LCD proofs'}
def digest(path):return hashlib.sha256(path.read_bytes()).hexdigest()
def log(case):
 r=json.loads((p/case/'RECEIPT.json').read_text());assert r['passed'] and r['native_thread_returned'];assert not r.get('cleanup_error')
 s='\n'.join(x for x in (p/case/'logcat.txt').read_text().splitlines() if re.match(r'^\s*[\d.]+\s+'+str(r['pid'])+r'\s+',x))
 assert 'session mode=performance cpu=Dynarmic renderer=atlas' in s and 'resolution=1' in s
 assert 'atlas_validated_reuse hardware=1 ubo=1 layout=1 state=1 packed_fetch=1' in s
 assert 'GLES debug observer installed' in s and not any('CaraGLES:' in x and 'source=0x' in x for x in s.splitlines())
 assert 'CaraReplay: stop frame=721 loaded=1' in s
 assert 'no current context' not in (p/case/'postexit-full-pid-log.stdout').read_text().lower()
 return s

def rows(s,tag,fields=None):
 out={}
 for line in s.splitlines():
  m=re.search(r'CaraPerf: '+tag+r' end=(\d+) (.*)',line)
  if not m:continue
  end=int(m[1]);assert end not in out
  d=dict(re.findall(r'(\w+)=([^ ]+)',m[2]));out[end]={k:v for k,v in d.items() if not k.endswith('_ms') and (fields is None or k in fields)}
 assert sorted(out)==[121,241,361,481,601,721],(tag,out.keys())
 return out
try:
 a,b=log('R7'),log('R8');assert 'depth_only_fbo active=1' not in a+b
 assert 'readonly_color_no_images active=1 allow_shadow=0' in a and 'readonly_color_no_images active=1 allow_shadow=0' in b
 assert rows(a,'readonly_color')==rows(b,'readonly_color')
 assert 'copy_image_rgb8 active=1' not in a+b
 assert 'PICA completion policy reference enabled=0' in a and 'PICA completion policy reference enabled=1' not in a
 assert 'PICA completion policy reference enabled=1' in b and 'PICA completion policy reference enabled=0' not in b
 import configparser
 for case,value in [('R7','False'),('R8','True')]:
  c=configparser.ConfigParser();c.read(p/case/'profile.ini');assert c['Debug']['pica_completion_policy_reference']==value
  assert c['Debug']['gles_copy_image_rgb8']=='False'
  assert c['Debug']['idle_window_poll']=='True'
  assert c['Debug']['retain_color_no_images']=='True'
 proofs=[]
 for f in [211,212,413,414]:
  for ext in ['json','rgba']:assert (p/'R7'/f'frame-{f}.{ext}').read_bytes()==(p/'R8'/f'frame-{f}.{ext}').read_bytes(),('capture differs',f,ext)
  proofs.append({'frame':f,'raw_sha256':digest(p/'R7'/f'frame-{f}.rgba'),'guest_ticks':json.loads((p/'R7'/f'frame-{f}.json').read_text())['guest_ticks']})
 for d in ['nand','sdmc','sysdata']:assert json.loads((p/'R7'/f'guest-files-{d}.json').read_text())==json.loads((p/'R8'/f'guest-files-{d}.json').read_text()),d
 tags=['staging','lut_phases','lut_sources','lit_index','work','reuse']
 for tag in tags:assert rows(a,tag)==rows(b,tag),('work differs',tag)
 assert rows(a,'window',{'clock','draws'})==rows(b,'window',{'clock','draws'})
 fills=rows(b,'readonly_color')
 for d in fills.values():assert int(d['attempts'])>=int(d['retained'])>0 and int(d['feedback_rejects'])+int(d['alias_rejects'])+int(d['retained'])<=int(d['attempts'])
 result.update(passed=True,raw_proofs=proofs,guest_files_exact=True,all_logged_work_counts_exact=True,work_tags=tags,GL_callback_errors=0,activation=fills)
except Exception as e:result['error']=repr(e)
(p/'COMPLETION-ODD-PAIR-GATE.json').write_text(json.dumps(result,indent=2));print(json.dumps(result,indent=2));raise SystemExit(0 if result['passed'] else 1)
