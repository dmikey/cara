"""Owned profiler/export stages. Recorder never acquires gameplay locks itself."""
from pathlib import Path
import os,time,json,signal,subprocess,threading,shutil,traceback

def write(p,d):Path(p).write_text(json.dumps(d,indent=2)+'\n')
def phase(owned,argv,folder,timeout,guard=None,stop=None,bundle=None,outputs=()):
    folder=Path(folder);folder.mkdir(exist_ok=False);logpath=folder/'process.log'
    child=None;reaped=False;status=None;usage=None;failure=None;cleanup=[];members=[];rssmax=0
    start=time.monotonic();end=None;failure_traceback=None;cleanup_errors=[]
    def take():
        nonlocal reaped,status,usage,end
        if reaped:return True
        pid,st,ru=os.wait4(child.pid,os.WNOHANG)
        if pid:reaped=True;status=os.waitstatus_to_exitcode(st);child.returncode=status;usage=ru;end=time.monotonic()
        return reaped
    try:
        if guard:guard()
        if shutil.disk_usage(folder).free<4*2**30:raise RuntimeError('Less than4GiB free')
        with logpath.open('xb')as log:
            child=subprocess.Popen(argv,stdout=log,stderr=subprocess.STDOUT,start_new_session=True)
            write(folder/'LAUNCH.json',{'argv':list(map(str,argv)),'pid':child.pid,'session':child.pid})
            while True:
                done=take()
                if guard:guard()
                if stop is not None and stop.is_set():raise RuntimeError('Owned diagnostic stop requested')
                if logpath.stat().st_size>2**20:raise RuntimeError('Profiler/export log exceeds1MiB')
                samples=owned.session_sample(child.pid);rss=sum(x['rss_bytes']for x in samples);rssmax=max(rssmax,rss)
                if rss>4*2**30:raise RuntimeError('Profiler/export sampledRSS exceeds4GiB')
                for path,limit in outputs:
                    if Path(path).exists() and Path(path).stat().st_size>limit:raise RuntimeError('Export output bound exceeded')
                if bundle is not None and Path(bundle).exists():
                    stats=[x.stat()for x in Path(bundle).rglob('*')if x.is_file()]
                    if sum(x.st_size for x in stats)>256*2**20 or sum(x.st_blocks*512 for x in stats)>2**30:raise RuntimeError('Trace disk bound exceeded')
                if done:break
                if time.monotonic()-start>timeout:raise TimeoutError('Profiler/export active bound')
                time.sleep(.5)
            if usage is None or usage.ru_maxrss>4*2**30:raise RuntimeError('Profiler/export lifetimeRSS bound')
            if owned.session_members(child.pid):raise RuntimeError('Owned profiler/export descendants survived leader')
    except BaseException as e:failure=repr(e);failure_traceback=traceback.format_exc()
    finally:
        # Inventory/one-group errors cannot skip other groups or the receipt.
        def checked_take():
            try:return take()
            except BaseException as e:cleanup_errors.append({'operation':'wait4','error':repr(e)});return False
        def current_members():
            try:return owned.session_members(child.pid)
            except BaseException as e:cleanup_errors.append({'operation':'session_members','error':repr(e)});return None
        if child is not None:
            for sig,seconds in ((signal.SIGTERM,3),(signal.SIGKILL,3)):
                checked_take();members=current_members()
                if reaped and members==[]:break
                for group in sorted({m['pgid']for m in members}if members is not None else set()):
                    fresh=current_members()
                    if fresh is None or not any(m['pgid']==group for m in fresh):continue
                    try:os.killpg(group,sig);cleanup.append({'signal':sig.name,'pgid':group})
                    except ProcessLookupError:pass
                    except BaseException as e:cleanup_errors.append({'operation':'signal_group','group':group,'error':repr(e)})
                until=time.monotonic()+seconds
                while time.monotonic()<until:
                    checked_take();members=current_members()
                    if reaped and members==[]:break
                    time.sleep(.1)
            until=time.monotonic()+4
            while not reaped and time.monotonic()<until:checked_take();time.sleep(.1)
            members=current_members()
            if not reaped:failure=(failure or '')+'; child unreaped after bounded cleanup'
            if members is None or members:failure=(failure or '')+'; owned survivors unknown or present'
        result={'passed':failure is None and reaped and status==0 and not cleanup and not cleanup_errors and members==[],'failure':failure,'failure_traceback':failure_traceback,'cleanup_errors':cleanup_errors,'pid':child.pid if child else None,'reaped':reaped,'exit':status,'cleanup':cleanup,'session_members_after_reap':members,'sampled_session_rss_max_bytes':rssmax,'elapsed_seconds':end-start if end else None,'wait4':({'user_seconds':usage.ru_utime,'kernel_seconds':usage.ru_stime,'maxrss_bytes':usage.ru_maxrss}if usage else None),'bounds_scope':'SoftpolledsessionRSS,disk,log pluswait4childmax; nothardinstantaneousaggregateproof'}
        write(folder/'PROCESS.json',result)
    if not result['passed']:raise RuntimeError('Owned diagnostic stage failed: '+str(folder))
    return result

class Recorder:
    def __init__(self,owned,folder,backend,tracer,options):
        self.owned=owned;self.folder=Path(folder);self.backend=backend;self.tracer=tracer;self.options=options
        self.stop=threading.Event();self.done=threading.Event();self.failed=threading.Event();self.result={}
        self.thread=threading.Thread(target=self.collect)
    def start(self):self.thread.start()
    def collect(self):
        try:
            marker=self.folder/'guest'/('frame-1600/metal-benchmark-frame.json'if self.backend=='metal'else'native-frame-1600.json')
            deadline=time.monotonic()+210
            while not marker.exists():
                if self.stop.is_set()or self.done.is_set():raise RuntimeError('Native stopped before frame1600 recorder admission')
                if time.monotonic()>deadline:raise TimeoutError('Frame1600 recorder admission bound')
                time.sleep(.1)
            pid=json.loads((self.folder/'native/LAUNCH.json').read_text())['pid'];trace=self.folder/'capture.trace'
            argv=[self.tracer,'record','--template','Time Profiler','--instrument','Points of Interest','--recording-options',str(self.options),'--attach',str(pid),'--time-limit','60s','--no-prompt','--output',str(trace)]
            # Main native monitor owns the gameplay lock check while active;
            # close() owns that same check after native exit. Never nest it here.
            self.result=phase(self.owned,argv,self.folder/'recorder',110,stop=self.stop,bundle=trace)
            self.result['native_pid']=pid
        except BaseException as e:self.result['collector_failure']=repr(e);self.result['collector_traceback']=traceback.format_exc();self.failed.set()
        finally:write(self.folder/'RECORDER.json',self.result)
    def close(self,native_passed,guard):
        self.done.set()
        if not native_passed:self.stop.set()
        deadline=time.monotonic()+124;error=None
        while self.thread.is_alive()and time.monotonic()<deadline:
            try:guard()
            except BaseException as e:error=repr(e);self.stop.set()
            self.thread.join(.5)
        if self.thread.is_alive():self.stop.set();self.thread.join(12)
        if self.thread.is_alive()or error or self.failed.is_set()or not self.result.get('passed'):
            raise RuntimeError('Recorder closure failed:'+str(error or self.result))
