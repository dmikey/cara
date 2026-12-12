"""One explicit reviewed CP2 release; original quiet implementation unchanged."""
from pathlib import Path
import hashlib,json,os,sys,time,importlib.util,traceback
sys.dont_write_bytecode=True
HERE=Path(__file__).resolve().parent
ready_bytes=(HERE/'SOURCE-READY.json').read_bytes();ready=json.loads(ready_bytes)
for filename,digest in ready['files'].items():
    assert Path(filename).name==filename and hashlib.sha256((HERE/filename).read_bytes()).hexdigest()==digest
for filename,digest in ready['external_files'].items():assert hashlib.sha256(Path(filename).read_bytes()).hexdigest()==digest
sha=hashlib.sha256(ready_bytes).hexdigest()
review=json.loads((HERE/'INDEPENDENT-REVIEW.json').read_text());assert review['passed'] is True and review['source_ready_sha256']==sha
assert not (HERE/'CP2').exists() and not (HERE/'RELEASE.json').exists()
spec=importlib.util.spec_from_file_location('actual_owned',Path('/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-parallel-resume-20261207/build-prep/owned.py'))
owned=importlib.util.module_from_spec(spec);spec.loader.exec_module(owned)
import monitor_guard
lock=HERE/'.host-monitor-CP2.lock'
fd=os.open(lock,os.O_CREAT|os.O_EXCL|os.O_RDWR|os.O_NOFOLLOW,0o600);os.close(fd)
monitor_guard.install(owned,lock)
owned.quiet(os.getsid(0))
release={'released':True,'source_ready_sha256':sha,'review_passed':True,'host_slot':'MALI_ONLY','clock':'HOST_CLOCK_MONOTONIC','expires_monotonic':time.clock_gettime(time.CLOCK_MONOTONIC)+600,'cases':['CP2'],'next_case':None,'supervisor_pid':os.getpid(),'monitor_guard_path':str(lock),'monitor_guard_sha256':hashlib.sha256((HERE/'monitor_guard.py').read_bytes()).hexdigest()}
(HERE/'RELEASE.json').write_text(json.dumps(release,indent=2)+'\n')
try:
    receipt=owned.run([sys.executable,str(HERE/'run_case.py'),'CP2','1','diagnostic'],os.environ.copy(),HERE/'host-attempt-1',240)
    print({k:receipt[k] for k in ['passed','exit','reaped','quiet_checks','cleanup']})
except BaseException as exc:
    (HERE/'LAUNCH-FAILURE.json').write_text(json.dumps({'error':repr(exc),'traceback':traceback.format_exc(),'context':getattr(exc,'cara_guard_context',None)},indent=2)+'\n')
    raise
