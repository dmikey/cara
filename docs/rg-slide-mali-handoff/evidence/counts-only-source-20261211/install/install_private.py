"""One private APK replacement only; does not boot a ROM or mutate data roots."""
from pathlib import Path
import hashlib,json,subprocess,tempfile,time,os,signal
P=Path(__file__).resolve().parent;ADB='/Volumes/Fast/CaraBuild/cara-slide-main-profile-20261208/tools/platform-tools/adb';D='RGSLD005271591';PKG='org.cara.emu.debug';ROOT='/sdcard/Android/data/'+PKG+'/files'
SIGNED=P/'private-signed/app-local-signed.apk'
ready_raw=(P/'INSTALL2-SOURCE-READY.json').read_bytes();ready=json.loads(ready_raw);release=json.loads((P/'INSTALL2-RELEASE.json').read_text())
assert release['released'] is True and release['source_ready_sha256']==hashlib.sha256(ready_raw).hexdigest()
assert release['supervisor_pid']==os.getppid() and release['host_slot']=='MALI_ONLY'
assert release['clock']=='HOST_MONOTONIC' and 0<release['expires_monotonic']-time.monotonic()<=300
for filename,digest in ready['public_files_sha256'].items():assert hashlib.sha256(Path(filename).read_bytes()).hexdigest()==digest,filename
from android_private_paths import quoted_private_apk_path
OUT=P/'install-attempt-2';OUT.mkdir(exist_ok=False)
old_apk='72a36c5fa7cba77e06b58b014c261601d6daed64e3dd876150571faadf89ed0d'
seed='7e3392003ee4facd8a3712e921c8b00f71cf7f7126dccd5038f580434cb17e3e';config='5302e430d1b1ecdf3dc9e47b9232048d3277d1c9b9a30461d69d7dcb622f2a27'
report={'passed':False,'installed':False,'native_boot':False,'commands':[],'device_identity_verified':False,'replacement_status':'not_attempted','data_proof_scope':'Selected old frozen taskseed archive and original active config only; not all guest/public file bytes'};active=[]
def close(q):
 if q.poll() is None:q.terminate()
 try:q.wait(timeout=2)
 except subprocess.TimeoutExpired:q.kill();q.wait(timeout=2)
def command(args,label,timeout=8,pulse=False):
 # Inherit outer owned session: any descendant remains within original monitor's cleanup.
 with tempfile.TemporaryFile() as log:
  q=subprocess.Popen([str(x) for x in args],stdout=log,stderr=subprocess.STDOUT);active.append(q);start=time.monotonic();nextpulse=start
  try:
   while q.poll() is None:
    assert time.monotonic()-start<timeout,'Command deadline '+label
    assert log.tell()<=1048576,'Command output bound '+label
    if pulse and time.monotonic()>=nextpulse:protected();nextpulse=time.monotonic()+.5
    time.sleep(.05)
   assert q.returncode==0,'Command failed '+label
   assert log.tell()<=1048576,'Command output bound '+label
   log.seek(0);raw=log.read(1048577);assert len(raw)<=1048576
   report['commands'].append({'label':label,'exit':q.returncode,'bytes':len(raw)})
   return raw.decode().strip()
  finally:close(q);active.remove(q)
def shell(text,label,**kw):return command([ADB,'-s',D,'shell',text],label,**kw)
def protected():
 assert shell('pidof org.cara.emu org.cara.emu.malipreview org.cara.emu.maliissue353 || true','protected-absence')=='','Protected user app appeared'
def data_hashes():
 return {'seed':shell('sha256sum '+ROOT+'/stable-subrect-gadd-seed/states/0004000000055F00.01.carastate','old-seed-sha').split()[0],'config':shell('sha256sum '+ROOT+'/cara-emu/config/config-mmj.ini','original-config-sha').split()[0]}
def apk_hash():
 path=shell('pm path '+PKG,'private-apk-path')
 return shell('sha256sum '+quoted_private_apk_path(path),'private-apk-sha').split()[0]
def interrupted(sig,frame):raise RuntimeError('Install wrapper interrupted')
for sig in (signal.SIGTERM,signal.SIGHUP,signal.SIGINT):signal.signal(sig,interrupted)
try:
 gate=json.loads((P/'SIGNED-ARTIFACT-GATE.json').read_text());assert gate['passed'] and gate['package']==PKG and gate['debuggable'] is True
 assert gate['certificate_SHA256']=='6cb2845c923991221b19528bacf3d833dfbd81d3c2265e2813a1bb1d5dd6cfc3'
 assert hashlib.sha256(SIGNED.read_bytes()).hexdigest()==gate['signed_apk_SHA256']
 assert command([ADB,'-s',D,'get-state'],'authorization')=='device'
 assert shell('getprop ro.product.model','physical-model')=='RG Slide';report['device_identity_verified']=True
 protected();assert 'mWakefulness=Awake' in shell('dumpsys power','awake')
 assert apk_hash()==old_apk
 shell('am force-stop '+PKG,'close-owned-private');assert shell('pidof '+PKG+' || true','owned-private-closed')==''
 before=data_hashes();assert before=={'seed':seed,'config':config};report['before_data_hashes']=before
 protected();report['mutation_intent']='adb install -r -d private signed APK only';report['replacement_status']='indeterminate_until_reconciled'
 (OUT/'REPORT.json').write_text(json.dumps(report,indent=2)+'\n')
 result=command([ADB,'-s',D,'install','-r','-d',SIGNED],'replace-private-apk',timeout=40,pulse=True);assert result.splitlines()[-1]=='Success'
 report['installed']=True;report['replacement_status']='new_apk_installed'
 assert apk_hash()==gate['signed_apk_SHA256']
 protected();assert shell('pidof '+PKG+' || true','no-auto-launch')==''
 after=data_hashes();assert before==after;report['after_data_hashes']=after;report['passed']=True
except BaseException as e:report['failure']=repr(e);raise
finally:
 errors=[]
 for q in list(active):
  try:close(q)
  except BaseException as e:errors.append(repr(e))
 if report['device_identity_verified']:
  try:
   final=apk_hash();report['final_apk_sha256']=final
   report['replacement_status']='new_apk_installed' if final==gate['signed_apk_SHA256'] else 'old_apk_retained' if final==old_apk else 'unknown_apk'
   report['installed']=final==gate['signed_apk_SHA256']
   if not report['installed']:report['passed']=False
  except BaseException as e:report['replacement_status']='indeterminate';errors.append(repr(e))
  try:
   shell('am force-stop '+PKG,'final-owned-close');assert shell('pidof '+PKG+' || true','final-owned-absent')==''
  except BaseException as e:errors.append(repr(e))
 report['cleanup_errors']=errors
 if errors:report['passed']=False
 (OUT/'REPORT.json').write_text(json.dumps(report,indent=2)+'\n')
 if errors:raise RuntimeError('Independent private cleanup failed')
assert report['passed'],'Final install/reconciliation gate failed; receipt preserved'
print(json.dumps({k:v for k,v in report.items() if k!='commands'},indent=2))
