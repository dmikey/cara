from pathlib import Path
import hashlib,json,subprocess,zipfile,struct,os,stat,tempfile
P=Path(__file__).resolve().parent
B=Path('/Volumes/Fast/CaraBuild/cara-slide-main-profile-20261208')
JAVA=B/'tools/jdk-17.0.21.1+2-jre/Contents/Home/bin/java';KEYTOOL=JAVA.with_name('keytool')
KEY=B/'private/profiling.p12';PASSWORD=B/'private/password'
A=P/'ci-artifacts/cara-android-arm64-atlas-cpu-jit/app-debug.apk'
JAR=P/'ci-artifacts/slide-native-symbols-atlas/apksigner.jar'
EXPECTED='6cb2845c923991221b19528bacf3d833dfbd81d3c2265e2813a1bb1d5dd6cfc3'
def run(argv,timeout=8):
 with tempfile.TemporaryFile() as log:
  r=subprocess.run([str(x) for x in argv],stdout=log,stderr=subprocess.STDOUT,timeout=timeout)
  assert log.tell()<=65536,'Bounded signer output exceeded'
  log.seek(0);output=log.read(65537)
 assert r.returncode==0,'Signer tool failed (no credential output retained)'
 return output.decode()
def certificate(text):
 import re
 m=re.findall(r'SHA256: ([0-9A-F:]+)',text);assert len(m)==1
 return m[0].replace(':','').lower()
for x in (KEY,PASSWORD):
 st=x.lstat();assert stat.S_ISREG(st.st_mode) and st.st_uid==os.getuid() and (st.st_mode&0o777)==0o600
# Password is consumed by tool from protected file; never read/copied/printed here.
cert=certificate(run([KEYTOOL,'-list','-v','-storetype','PKCS12','-keystore',KEY,'-storepass:file',PASSWORD]))
assert cert==EXPECTED,'Existing private identity mismatch'
audit=json.loads((P/'ARTIFACT-NATIVE-AUDIT.json').read_text())
assert hashlib.sha256(A.read_bytes()).hexdigest()==audit['apk_sha256']
D=P/'private-signed';D.mkdir(exist_ok=False);SIGNED=D/'app-local-signed.apk'
with zipfile.ZipFile(A) as archive:manifest=archive.read('AndroidManifest.xml')
# Narrow binary XML parser: package and application debuggable are actual typed attributes.
def strings(blob):
 h,size,count,styles,flags,start,styleoff=struct.unpack_from('<HIIIIII',blob,2)
 offsets=struct.unpack_from('<'+'I'*count,blob,h);out=[]
 def length(pos,utf8):
  if utf8:
   x=blob[pos];return (((x&127)<<8)|blob[pos+1],pos+2) if x&128 else (x,pos+1)
  x=struct.unpack_from('<H',blob,pos)[0];return (((x&32767)<<16)|struct.unpack_from('<H',blob,pos+2)[0],pos+4) if x&32768 else (x,pos+2)
 for off in offsets:
  pos=start+off
  if flags&256:
   _,pos=length(pos,True);n,pos=length(pos,True);out.append(blob[pos:pos+n].decode())
  else:n,pos=length(pos,False);out.append(blob[pos:pos+2*n].decode('utf-16le'))
 return out
assert struct.unpack_from('<H',manifest)[0]==3
pos=struct.unpack_from('<H',manifest,2)[0];pool=None;package=None;debug=None
while pos<len(manifest):
 kind,head,size=struct.unpack_from('<HHI',manifest,pos);assert size>=head and pos+size<=len(manifest)
 chunk=manifest[pos:pos+size]
 if kind==1:pool=strings(chunk)
 if kind==0x102:
  assert pool is not None
  name=pool[struct.unpack_from('<I',chunk,20)[0]]
  start,step,n=struct.unpack_from('<HHH',chunk,24)
  for i in range(n):
   off=16+start+i*step;ns,aname,raw=struct.unpack_from('<III',chunk,off);vsize,zero,typ,data=struct.unpack_from('<HBBI',chunk,off+12)
   attr=pool[aname];value=pool[data] if typ==3 else data
   if name=='manifest' and attr=='package':package=value
   if name=='application' and attr=='debuggable':
    assert ns!=0xffffffff and pool[ns]=='http://schemas.android.com/apk/res/android' and typ==0x12;debug=value!=0
 pos+=size
assert package=='org.cara.emu.debug' and debug is True
run([JAVA,'-jar',JAR,'sign','--ks',KEY,'--ks-type','PKCS12','--ks-pass','file:'+str(PASSWORD),'--out',SIGNED,A],12)
# Omit --key-pass: signer uses same protected keystore password; no second file read.
verification=run([JAVA,'-jar',JAR,'verify','--verbose','--print-certs',SIGNED])
assert 'Signer #1 certificate SHA-256 digest: '+EXPECTED in verification
with zipfile.ZipFile(A) as old,zipfile.ZipFile(SIGNED) as new:
 for name in ('lib/arm64-v8a/libmain.so','lib/arm64-v8a/libyuv.so','AndroidManifest.xml'):
  assert old.read(name)==new.read(name),name
 manifest=new.read('AndroidManifest.xml')
result={'passed':True,'source':audit['source'],'natural_engine':audit['natural_engine'],'package':package,'debuggable':debug,'certificate_SHA256':EXPECTED,'signed_apk_SHA256':hashlib.sha256(SIGNED.read_bytes()).hexdigest(),'native_manifest_bytes_unchanged':True,'private_signer_reused':True,'credential_handling':'Existing protected file arguments only; no secret bytes read/copied/exported/printed by wrapper','installed':False,'genuine_new_seed_pending':True}
(P/'SIGNED-ARTIFACT-GATE.json').write_text(json.dumps(result,indent=2)+'\n');print(json.dumps(result,indent=2))
