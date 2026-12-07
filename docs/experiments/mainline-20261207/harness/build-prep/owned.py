"""Owned sessions, exclusive wait4; cleanup may signal owned surviving descendant
groups after leader reap. Never signal a reaped leader or user/global processes."""
import errno, fcntl, json, os, signal, subprocess, time
from pathlib import Path
import sys
sys.dont_write_bytecode=True
sys.path.insert(0,str(Path(__file__).resolve().parent/'helpers'))
import replay

def write(path,value):path.write_text(json.dumps(value,indent=2)+'\n')
def process_rows():
    text=subprocess.check_output(['/bin/ps','-axo','pid=,pgid=,comm='],text=True,timeout=5)
    return [(int(pid),int(group),command) for pid,group,command in (line.split(None,2) for line in text.splitlines() if line.strip())]
def session_of(pid):
    try:return os.getsid(pid)
    except ProcessLookupError:return None # Process vanished between ps snapshot and getsid.
def foreign_processes(rows,owned_session=None):
    conflicts=[]
    for pid,group,command in rows:
        if not replay.FOREIGN.fullmatch(Path(command).name):continue
        sid=session_of(pid)
        if sid is None:continue
        if owned_session is not None and sid==owned_session:continue
        conflicts.append({'pid':pid,'pgid':group,'sid':sid,'command':command})
    return conflicts
def quiet(owned_session=None):
    chip=subprocess.check_output(['/usr/sbin/sysctl','-n','machdep.cpu.brand_string'],text=True,timeout=4).strip()
    if chip!='Apple M1':raise RuntimeError('Replay requires the Apple M1 host')
    rows=process_rows()
    for name in replay.APPS:
        if any('/'+name.lower()+'/contents/macos/' in command.lower() for _,_,command in rows):raise RuntimeError('Installed '+name+' is running')
        manifest=Path.home()/'Applications'/name/'Contents/Resources/build.json'
        if not manifest.is_file():raise RuntimeError('Installed app manifest missing')
        lock=Path(json.loads(manifest.read_text())['user_dir']).expanduser()/'.gameplay.lock'
        if lock.exists():
            with lock.open('rb') as stream:fcntl.flock(stream,fcntl.LOCK_EX|fcntl.LOCK_NB)
    conflicts=foreign_processes(rows,owned_session)
    if conflicts:raise RuntimeError('Foreign renderer/compiler processes: '+repr(conflicts))
def session_members(sid):
    return [{'pid':pid,'pgid':group,'sid':sid,'command':command} for pid,group,command in process_rows() if session_of(pid)==sid]
def raw_host():
    return {'loadavg':os.getloadavg(),'process_cpu_observation':subprocess.check_output(['/bin/ps','-axo','pid=,pgid=,%cpu=,time=,comm='],text=True,timeout=5),
            'admission':'No arbitrary host CPU threshold. Installed app and foreign renderer/compiler exclusion only.'}
# NEW supervision revision: bounded session RSS and cleanup survives leader reap.
RSS_LIMIT=4*2**30
LOG_LIMIT=16*2**20

def session_sample(sid):
    text=subprocess.check_output(['/bin/ps','-axo','pid=,pgid=,rss=,comm='],text=True,timeout=5)
    rows=[]
    for line in text.splitlines():
        parts=line.split(None,3)
        if len(parts)!=4:continue
        pid,group,rss,command=int(parts[0]),int(parts[1]),int(parts[2]),parts[3]
        if session_of(pid)==sid:rows.append({'pid':pid,'pgid':group,'rss_bytes':rss*1024,'command':command})
    return rows

def run(argv,env,folder,timeout):
    folder=Path(folder);folder.mkdir(parents=True,exist_ok=False)
    quiet();before=raw_host();child=None;reaped=False;status=None;usage=None;failure=None;cleanup=[];checks=1
    logpath=folder/'process.log';start=None;end=None;rss_max=None;samples=0;members=[]
    def take():
        nonlocal reaped,status,usage,end
        if reaped:return True
        pid,st,ru=os.wait4(child.pid,os.WNOHANG)
        if pid:reaped=True;status=os.waitstatus_to_exitcode(st);child.returncode=status;usage=ru;end=time.monotonic()
        return reaped
    def monitor():
        nonlocal rss_max,samples
        rows=session_sample(child.pid);current=sum(r['rss_bytes']for r in rows)
        samples+=int(bool(rows))
        if rows:rss_max=current if rss_max is None else max(rss_max,current)
        if current>RSS_LIMIT:raise RuntimeError('Owned-session sampled RSS exceeds4GiB')
        if logpath.stat().st_size>LOG_LIMIT:raise RuntimeError('Owned combined log exceeds16MiB')
    def interrupted(sig,frame):raise RuntimeError('Supervisor interrupted by signal '+str(sig))
    saved_handlers={sig:signal.getsignal(sig)for sig in(signal.SIGTERM,signal.SIGHUP,signal.SIGINT)}
    for sig in saved_handlers:signal.signal(sig,interrupted)
    try:
        with logpath.open('xb')as log:
            start=time.monotonic();child=subprocess.Popen(argv,env=env,stdout=log,stderr=subprocess.STDOUT,start_new_session=True)
            write(folder/'LAUNCH.json',{'argv':argv,'pid':child.pid,'pgid':child.pid,'session':child.pid})
            while True:
                done=take();monitor()
                if done:break
                quiet(child.pid);checks+=1
                if time.monotonic()-start>timeout:raise TimeoutError('Owned stage active deadline')
                time.sleep(.5)
            if usage is None or usage.ru_maxrss>RSS_LIMIT:raise RuntimeError('Owned child wait4 lifetime maximum RSS exceeds4GiB or missing')
            if session_members(child.pid):raise RuntimeError('Owned session descendants survived leader; clean then fail')
    except BaseException as e:failure=repr(e)
    finally:
        # Own session membership is freshly checked before each group signal.
        # Leader reap does not release responsibility for its surviving groups.
        for sig in saved_handlers:signal.signal(sig,signal.SIG_IGN)
        if child is not None:
            for sig,seconds in((signal.SIGTERM,3),(signal.SIGKILL,3)):
                take();members=session_members(child.pid)
                if reaped and not members:break
                for group in sorted({m['pgid']for m in members}):
                    fresh=[m for m in session_members(child.pid)if m['pgid']==group]
                    if not fresh:continue
                    try:os.killpg(group,sig);cleanup.append({'signal':sig.name,'pgid':group,'session':child.pid,'members':fresh})
                    except ProcessLookupError:pass
                until=time.monotonic()+seconds
                while time.monotonic()<until:
                    take();members=session_members(child.pid)
                    if reaped and not members:break
                    time.sleep(.1)
            until=time.monotonic()+4
            while not reaped and time.monotonic()<until:take();time.sleep(.1)
            members=session_members(child.pid)
            if not reaped:failure=(failure or '')+'; unreaped child after bounded cleanup'
            if members:failure=(failure or '')+'; owned session survivors after bounded cleanup'
        receipt={'passed':failure is None and reaped and status==0 and not cleanup and not members,'failure':failure,'pid':child.pid if child else None,
                 'reaped':reaped,'exit':status,'cleanup':cleanup,'session_members_after_reap':members,'quiet_checks':checks,'host_before':before,
                 'host_after':raw_host(),'native_or_stage_launch_to_observed_reap_seconds':end-start if end is not None else None,
                 'wait4':({'user_seconds':usage.ru_utime,'kernel_seconds':usage.ru_stime,'total_seconds':usage.ru_utime+usage.ru_stime,'maxrss_bytes':usage.ru_maxrss}if usage else None),
                 'sampled_session_rss_max_bytes':rss_max,'session_rss_samples':samples,
                 'memory_scope':'4GiB sampled session aggregate plus per-child postexit wait4 maximum; not hard aggregate between samples',
                 'cleanup_policy':'Fresh own session groups only, TERM3s KILL3s then wait4s; cleanup descendants even after leader reap. No global/user-app signals.'}
        write(folder/'PROCESS.json',receipt)
        for sig,handler in saved_handlers.items():signal.signal(sig,handler)
    if not receipt['passed']:raise RuntimeError('Owned stage failed; preserved receipt: '+str(folder))
    quiet();return receipt
