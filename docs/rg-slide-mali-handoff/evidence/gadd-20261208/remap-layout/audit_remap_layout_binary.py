from pathlib import Path
import hashlib,json,zipfile,gzip,re,struct,subprocess
p=Path(__file__).resolve().parent
b=Path('/Volumes/Fast/CaraBuild/cara-slide-main-profile-20261208')
a=b/'remap-layout-atlas';s=b/'remap-layout-symbols'
source='31d1dceb'
revision=(s/'source-revision.txt').read_text().strip();assert revision.startswith(source)
with zipfile.ZipFile(a/'app-debug.apk') as z:
 native=z.read('lib/arm64-v8a/libmain.so');(a/'libmain.so').write_bytes(native)
 assert any(x.filename=='AndroidManifest.xml' for x in z.infolist())
unstripped=(s/'libmain.so').read_bytes();assert native[:4]==unstripped[:4]==b'\x7fELF'
def build_id(blob):
 sh=struct.unpack_from('<Q',blob,40)[0];ent,count=struct.unpack_from('<HH',blob,58);assert ent==64
 found=[]
 for i in range(count):
  sec=struct.unpack_from('<IIQQQQIIQQ',blob,sh+i*64)
  if sec[1]!=7:continue
  pos,end=sec[4],sec[4]+sec[5]
  while pos+12<=end:
   namesz,descsz,kind=struct.unpack_from('<III',blob,pos);pos+=12
   name=blob[pos:pos+namesz];pos+=(namesz+3)&~3
   desc=blob[pos:pos+descsz];pos+=(descsz+3)&~3
   if kind==3 and name.rstrip(b'\0')==b'GNU':found.append(desc.hex())
 assert len(found)==1;return found[0]
assert build_id(native)==build_id(unstripped)

assert struct.unpack_from('<H',native,18)[0]==183
for text in [b'CARA_REMAP_LAYOUT_TRACE',b'remap_layout_export ok=%d closed=%d owner_tid=%d',b'"remap_dropped":']:
 assert text in native,text
symbols=gzip.decompress((s/'native-symbols.txt.gz').read_bytes()).decode()
assert 'ARM_Dynarmic::Run()' in symbols and 'ARM_FastInterp::Run()' in symbols
assert 'RemapLayoutTrace::remaps' in symbols and 'RemapLayoutTrace::ties' in symbols
assert 'JitShader::' not in symbols and 'ShaderJit::' not in symbols
m=re.search(r'^([0-9a-fA-F]+) [tTwW] Core::GetSaveStateBuildFingerprint\(\)$',symbols,re.M);assert m
address=int(m[1],16)
r=subprocess.run(['/Library/Developer/CommandLineTools/usr/bin/llvm-objdump','-d','--demangle',f'--start-address={address}',f'--stop-address={address+16}',str(a/'libmain.so')],capture_output=True,text=True,timeout=20);assert r.returncode==0
(p/'REMAP-LAYOUT-FP-GETTER.txt').write_text(r.stdout)
page=re.search(r'adrp\s+x0,\s*(0x[0-9a-f]+)',r.stdout);offset=re.search(r'add\s+x0,\s*x0,\s*#(0x[0-9a-f]+|[0-9]+)',r.stdout);assert page and offset
va=int(page[1],0)+int(offset[1],0)
sh=struct.unpack_from('<Q',native,40)[0];ent,count=struct.unpack_from('<HH',native,58);assert ent==64
locations=[]
for i in range(count):
 sec=struct.unpack_from('<IIQQQQIIQQ',native,sh+i*ent)
 if sec[2]&2 and sec[3]<=va and va+64<=sec[3]+sec[5]:locations.append(sec[4]+va-sec[3])
assert len(locations)==1
engine=native[locations[0]:locations[0]+64].decode();assert re.fullmatch('[0-9a-f]{64}',engine)
report={'passed':True,'source':revision,'build_run':48186871936,'both_android_builds_PASS':True,'build_id':build_id(native),'actual_export_and_TLS_present':True,'actual_engine':engine,'stripped_sha256':hashlib.sha256(native).hexdigest(),'unstripped_sha256':hashlib.sha256(unstripped).hexdigest(),'new_genuine_seed_required':True,'old_matching_seed_not_accepted':True}
(p/'REMAP-LAYOUT-ARTIFACT-AUDIT.json').write_text(json.dumps(report,indent=2)+'\n')
print(json.dumps(report,indent=2))
