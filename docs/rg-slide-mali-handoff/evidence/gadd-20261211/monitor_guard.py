"""Serialize this task's unchanged quiet probes; never retry a gameplay lock."""
from pathlib import Path
import contextlib,fcntl,os,stat,time

@contextlib.contextmanager
def monitor_lock(path,timeout=12):
    path=Path(path)
    fd=os.open(path,os.O_RDWR|os.O_NOFOLLOW|os.O_CLOEXEC)
    phase='task_monitor_mutex'
    try:
        st=os.fstat(fd)
        assert stat.S_ISREG(st.st_mode) and stat.S_IMODE(st.st_mode)==0o600 and st.st_uid==os.getuid() and st.st_nlink==1
        deadline=time.monotonic()+timeout
        while True:
            try:fcntl.flock(fd,fcntl.LOCK_EX|fcntl.LOCK_NB);break
            except BlockingIOError:
                if time.monotonic()>=deadline:raise TimeoutError('Task monitor mutex timeout')
                time.sleep(.01)
        phase='actual_quiet_gameplay_probe'
        yield
    except BaseException as exc:
        exc.cara_guard_context={'phase':phase,'pid':os.getpid(),'task_guard_path':str(path)}
        raise
    finally:os.close(fd)

def install(module,path):
    original=module.quiet
    def quiet(owned_session=None):
        with monitor_lock(path):return original(owned_session)
    module.quiet=quiet
    return original
