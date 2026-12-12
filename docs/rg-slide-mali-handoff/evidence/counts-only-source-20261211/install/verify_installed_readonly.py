"""Read-only post-install identity/data/PID checks; never installs, closes or boots apps."""
from pathlib import Path
import json,hashlib,sys,os,time,subprocess,tempfile
P=Path(__file__).resolve().parent
raw=(P/'VERIFY-SOURCE-READY.json').read_bytes();ready=json.loads(raw);release=json.loads((P/'VERIFY-RELEASE.json').read_text())
assert release['released'] is True and release['source_ready_sha256']==hashlib.sha256(raw).hexdigest()
assert release['supervisor_pid']==os.getppid() and release['host_slot']=='MALI_ONLY'
assert release['clock']=='HOST_MONOTONIC' and 0<release['expires_monotonic']-time.monotonic()<=180
for f,h in ready['public_files_sha256'].items():assert hashlib.sha256(Path(f).read_bytes()).hexdigest()==h
from android_private_paths import quoted_private_apk_path
ADB='/Volumes/Fast/CaraBuild/cara-slide-main-profile-20261208/tools/platform-tools/adb';D='RGSLD005271591';PKG='org.cara.emu.debug';ROOT='/sdcard/Android/data/'+PKG+'/files';OUT=P/'postinstall-readonly-1';OUT.mkdir(exist_ok=False)
report={'passed':False,'scope':'Read-only selected private APK/old seed/config/PID gate; no ROM, install, close, seed mutation or whole-user-data claim'}
def run(args):
 with tempfile.TemporaryFile() as f:
  q=subprocess.run([str(x) for x in args],stdout=f,stderr=subprocess.STDOUT,timeout=3)
  assert q.returncode==0 and f.tell()<=1048576
  f.seek(0);return f.read(1048577).decode().strip()
def shell(s):return run([ADB,'-s',D,'shell',s])
def absent():
 assert shell('pidof org.cara.emu org.cara.emu.malipreview org.cara.emu.maliissue353 || true')==''
 assert shell('pidof '+PKG+' || true')==''
try:
 assert run([ADB,'-s',D,'get-state'])=='device' and shell('getprop ro.product.model')=='RG Slide';absent()
 gate=json.loads((P/'SIGNED-ARTIFACT-GATE.json').read_text());expected=gate['signed_apk_SHA256']
 installed=shell('sha256sum '+quoted_private_apk_path(shell('pm path '+PKG))).split()[0];assert installed==expected
 seed=shell('sha256sum '+ROOT+'/stable-subrect-gadd-seed/states/0004000000055F00.01.carastate').split()[0]
 config=shell('sha256sum '+ROOT+'/cara-emu/config/config-mmj.ini').split()[0]
 assert seed=='7e3392003ee4facd8a3712e921c8b00f71cf7f7126dccd5038f580434cb17e3e'
 assert config=='5302e430d1b1ecdf3dc9e47b9232048d3277d1c9b9a30461d69d7dcb622f2a27';absent()
 report.update(passed=True,actual_APK_SHA256=installed,old_seed_SHA256=seed,original_config_SHA256=config,private_PID_absent=True,protected_PIDs_absent=True,native_boot=False)
except BaseException as e:report['failure']=repr(e);raise
finally:(OUT/'REPORT.json').write_text(json.dumps(report,indent=2)+'\n')
print(json.dumps(report,indent=2))
