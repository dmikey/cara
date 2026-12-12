from pathlib import Path
import os,sys,json,time,subprocess,hashlib,tempfile,signal,importlib.util,fcntl
SOURCE=Path('/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-parallel-resume-20261207/build-prep/owned.py')
GUARD=Path('/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-slide-canonical-cpu-guarded-20261211/monitor_guard.py')
def mod(name,path):
 sp=importlib.util.spec_from_file_location(name,path);m=importlib.util.module_from_spec(sp);sp.loader.exec_module(m);return m
if len(sys.argv)>1:
 mode=sys.argv[1];root=Path(sys.argv[2]);result={};m=mod('actual_owned',SOURCE);g=mod('guard',GUARD)
 class FixturePath(type(Path())):
  @classmethod
  def home(cls):return cls(root)
 m.Path=FixturePath;m.replay.APPS=['QuietFixture.app'];m.process_rows=lambda:[]
 if mode=='serial-hold':
  original=m.fcntl.flock;inode=(root/'user/.gameplay.lock').stat().st_ino
  def flock(stream,flags):
   original(stream,flags)
   fd=stream if isinstance(stream,int) else stream.fileno()
   if os.fstat(fd).st_ino==inode:
    (root/'holder-ready').write_text('ready');time.sleep(.2)
  m.fcntl.flock=flock
 try:
  if mode=='timeout':
   with g.monitor_lock(root/'monitor.lock',timeout=.1):pass
  else:g.install(m,root/'monitor.lock');m.quiet()
  result={'passed':True}
 except BaseException as e:result={'passed':False,'error_type':type(e).__name__,'errno':getattr(e,'errno',None),'context':getattr(e,'cara_guard_context',None)}
 (root/(mode+'.json')).write_text(json.dumps(result));sys.exit(0)
out=Path('/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-slide-canonical-cpu-guarded-20261211/hostguard-fixture-1');out.mkdir(exist_ok=False)
with tempfile.TemporaryDirectory(prefix='cara-serialized-fixture-') as temporary:
 root=Path(temporary);user=root/'user';user.mkdir();(user/'.gameplay.lock').touch();manifest=root/'Applications/QuietFixture.app/Contents/Resources';manifest.mkdir(parents=True);(manifest/'build.json').write_text(json.dumps({'user_dir':str(user)}));fd=os.open(root/'monitor.lock',os.O_CREAT|os.O_EXCL|os.O_RDWR,0o600);os.close(fd)
 children=[]
 def child(mode):
  log=(out/(mode+'.log')).open('wb');q=subprocess.Popen([sys.executable,__file__,mode,str(root)],stdout=log,stderr=subprocess.STDOUT,start_new_session=True);children.append((q,log));return q
 try:
  a=child('serial-hold');deadline=time.monotonic()+5
  while not (root/'holder-ready').exists():
   assert a.poll() is None and time.monotonic()<deadline;time.sleep(.01)
  b=child('serial-probe');a.wait(timeout=5);b.wait(timeout=5)
  first=json.loads((root/'serial-hold.json').read_text());second=json.loads((root/'serial-probe.json').read_text());assert first['passed'] and second['passed']
  with (user/'.gameplay.lock').open('rb') as stream:
   fcntl.flock(stream,fcntl.LOCK_EX|fcntl.LOCK_NB);c=child('serial-owner');c.wait(timeout=5)
   actual=json.loads((root/'serial-owner.json').read_text());assert actual['error_type']=='BlockingIOError' and actual['errno']==35 and actual['context']['phase']=='actual_quiet_gameplay_probe'
  with (root/'monitor.lock').open('rb') as stream:
   fcntl.flock(stream,fcntl.LOCK_EX|fcntl.LOCK_NB);d=child('timeout');d.wait(timeout=5)
   timeout=json.loads((root/'timeout.json').read_text());assert timeout['error_type']=='TimeoutError' and timeout['context']['phase']=='task_monitor_mutex'
  result={'passed':True,'original_quiet_sha256':hashlib.sha256(SOURCE.read_bytes()).hexdigest(),'guard_sha256':hashlib.sha256(GUARD.read_bytes()).hexdigest(),'synthetic_fixture_scope':'Actual unchangedquiet function; onlyfixturehome/APPS/processinventory replaced; deliberate200ms gameplayprobehold models simultaneouschecks. Noinstalledapp/userlock/device touched.','serialized_checks':[first,second],'actual_held_gameplay_lock_rejected':actual,'monitor_mutex_timeout_failclosed':timeout,'children_reaped':True}
  (out/'RECEIPT.json').write_text(json.dumps(result,indent=2)+'\n');print(json.dumps(result,indent=2))
 finally:
  for q,log in children:
   if q.poll() is None:
    os.killpg(q.pid,signal.SIGTERM)
    try:q.wait(timeout=3)
    except subprocess.TimeoutExpired:os.killpg(q.pid,signal.SIGKILL);q.wait(timeout=3)
   log.close()
