from pathlib import Path
import hashlib,json,zipfile,gzip,re,struct,subprocess
p=Path(__file__).resolve().parent;a=p/'ci-artifacts/cara-android-arm64-atlas-cpu-jit';s=p/'ci-artifacts/slide-native-symbols-atlas'
rev=(s/'source-revision.txt').read_text().strip();assert rev=='5521aebeb062a6fd150321f8220fca86486dd184'
with zipfile.ZipFile(a/'app-debug.apk') as z:
 libraries=[x for x in z.namelist() if x.startswith('lib/') and x.endswith('.so')]
 assert libraries==['lib/arm64-v8a/libmain.so','lib/arm64-v8a/libyuv.so']
 yuv=z.read('lib/arm64-v8a/libyuv.so');assert yuv[:6]==b'\x7fELF\x02\x01' and struct.unpack_from('<H',yuv,18)[0]==183
 native=z.read('lib/arm64-v8a/libmain.so');(a/'libmain.so').write_bytes(native)
unstripped=(s/'libmain.so').read_bytes()
def sections(b):
 assert b[:6]==b'\x7fELF\x02\x01' and struct.unpack_from('<H',b,18)[0]==183
 sh=struct.unpack_from('<Q',b,40)[0];ent,n,idx=struct.unpack_from('<HHH',b,58);assert ent==64
 rows=[struct.unpack_from('<IIQQQQIIQQ',b,sh+i*64) for i in range(n)];names=b[rows[idx][4]:rows[idx][4]+rows[idx][5]]
 return {names[x[0]:].split(b'\0',1)[0].decode():x for x in rows}
def build_id(b,rows):
 found=[]
 for x in rows.values():
  if x[1]!=7:continue
  pos,end=x[4],x[4]+x[5]
  while pos+12<=end:
   ns,ds,k=struct.unpack_from('<III',b,pos);pos+=12;name=b[pos:pos+ns];pos+=(ns+3)&~3;desc=b[pos:pos+ds];pos+=(ds+3)&~3
   if k==3 and name.rstrip(b'\0')==b'GNU':found.append(desc.hex())
 assert len(found)==1;return found[0]
nrows,urows=sections(native),sections(unstripped)
allocated=b'\0'.join(native[x[4]:x[4]+x[5]] for x in nrows.values() if x[2]&2 and x[1]!=8)
for marker in (b'TestPhaseWallClock',b'TestPhaseCPUClock'):assert marker not in allocated,marker
def section(b,rows,name):x=rows[name];return b[x[4]:x[4]+x[5]]
assert section(native,nrows,'.text')==section(unstripped,urows,'.text')
assert build_id(native,nrows)==build_id(unstripped,urows)
symbols=gzip.decompress((s/'native-symbols.txt.gz').read_bytes()).decode()
for marker in ['ARM_Dynarmic::Run()','ARM_FastInterp::Run()']:assert marker in symbols,marker
for marker in ['JitShader::','ShaderJit::','TestClock','ReadPhaseWallClockForTest','TestPhaseWallClock','TestPhaseCPUClock']:assert marker not in symbols,marker
for marker in [b'profile_work_counts_only',b'work_counts schema=1',b'clock_scope=phase',b'timings_measured=false',b'Counts-only requires a fresh emulator process',b'CARA_PICA_COMPLETION_POLICY_REFERENCE']:
 assert marker in allocated,marker
inventory=json.loads((Path('/Volumes/Fast/GPT/cara-slide-gadd-state-cost-20261208/cara')/'docs/rg-slide-mali-handoff/evidence/counts-only-source-20261211/INTEGER-FIELD-INVENTORY.json').read_text())
for name,_ in inventory['fields']:assert name.encode()+b'\0' in allocated,name
m=re.search(r'^([0-9a-fA-F]+) [tTwW] Core::GetSaveStateBuildFingerprint\(\)$',symbols,re.M);assert m
address=int(m[1],16)
r=subprocess.run(['/Library/Developer/CommandLineTools/usr/bin/llvm-objdump','-d','--demangle',f'--start-address={address}',f'--stop-address={address+16}',str(a/'libmain.so')],capture_output=True,text=True,timeout=5);assert r.returncode==0 and len(r.stdout)<8192 and len(r.stderr)<8192
(p/'FP-GETTER.txt').write_text(r.stdout)
page=re.search(r'adrp\s+x0,\s*(0x[0-9a-f]+)',r.stdout);off=re.search(r'add\s+x0,\s*x0,\s*#(0x[0-9a-f]+|[0-9]+)',r.stdout);assert page and off
va=int(page[1],0)+int(off[1],0);loc=[x[4]+va-x[3] for x in nrows.values() if x[2]&2 and x[3]<=va and va+64<=x[3]+x[5]];assert len(loc)==1
fp=native[loc[0]:loc[0]+64].decode();assert re.fullmatch('[0-9a-f]{64}',fp) and fp!='bf77c21ae36197674f82845ca56dc22e3a9ba7e116643cf7b3c9e15659648b87'
result={'passed':True,'scope':'Offline native artifact identity/markers only; manifest, private signer, actual mode, genuine seed and device correctness remain separate.','source':rev,'libraries':libraries,'yuv_sha256':hashlib.sha256(yuv).hexdigest(),'workflow_run':48938523529,'stripped_sha256':hashlib.sha256(native).hexdigest(),'unstripped_sha256':hashlib.sha256(unstripped).hexdigest(),'apk_sha256':hashlib.sha256((a/'app-debug.apk').read_bytes()).hexdigest(),'text_sha256':hashlib.sha256(section(native,nrows,'.text')).hexdigest(),'build_id':build_id(native,nrows),'natural_engine':fp,'all205_field_markers':True,'cpu_Dynarmic_FastInterp_present':True,'shader_JIT_test_hooks_absent':True,'new_genuine_seed_required':True}
(p/'ARTIFACT-NATIVE-AUDIT.json').write_text(json.dumps(result,indent=2)+'\n');print(json.dumps(result,indent=2))
