"""SOURCE ONLY until exact root release: one private3file engine build, no emulator run."""
import fcntl
import hashlib
import json
import os
from pathlib import Path
import re
import selectors
import shutil
import signal
import subprocess
import sys
import time

HERE = Path(__file__).resolve().parent
LOG_LIMIT = 8 * 2**20
RSS_LIMIT = 3 * 2**30
MIN_FREE = 4 * 2**30
FOREIGN = re.compile(r'(?:clang(?:\+\+|-\d+)?|cc1plus|gcc|g\+\+|ld|lld|swift(?:c)?|java|javac|gradle|kotlinc|xcodebuild|ninja|cmake|metal(?:fe|lib)?|xctrace|cara(?:-metal-rom|-ios)?|citra(?:-qt)?|azahar(?:-qt)?)', re.I)

def sha(path, pulse=None):
    result = hashlib.sha256()
    with Path(path).open('rb') as stream:
        for chunk in iter(lambda: stream.read(2**20), b''):
            result.update(chunk)
            if pulse: pulse()
    return result.hexdigest()

def write(path, value):
    path.write_text(json.dumps(value, indent=2) + '\n')

def process_rows(timeout):
    output = subprocess.check_output(['/bin/ps', '-axo', 'pid=,ppid=,pgid=,rss=,lstart=,comm='], text=True, timeout=timeout)
    result = {}
    for line in output.splitlines():
        fields = line.split(None, 9)
        if len(fields) != 10: raise RuntimeError('Unexpected proper-host process schema')
        pid, parent, group, rss = map(int, fields[:4])
        result[pid] = {'parent':parent, 'group':group, 'rss':rss*1024,
                       'birth':' '.join(fields[4:9]), 'command':fields[9]}
    return result

def owned_members(processes, child, known):
    owned = {pid for pid, row in processes.items() if known.get(pid) == row['birth']}
    leader_live = (child is not None and child.returncode is None and child.pid in processes and
                   (child.pid not in known or known[child.pid] == processes[child.pid]['birth']))
    if child is not None:
        for pid in processes:
            at, visited = pid, set()
            while at in processes and at not in visited:
                if at in owned or (leader_live and at == child.pid):
                    owned.add(pid); break
                visited.add(at); at = processes[at]['parent']
    for pid in owned: known[pid] = processes[pid]['birth']
    return owned

def group_alive(group):
    try: os.killpg(group, 0); return True
    except ProcessLookupError: return False

def guard(ready, child=None, known=None, deadline=None):
    def budget():
        left = 3 if deadline is None else min(3, deadline-time.monotonic())
        if left <= 0: raise TimeoutError('Component stage deadline reached during guard')
        return left
    chip = subprocess.check_output(['/usr/sbin/sysctl', '-n', 'machdep.cpu.brand_string'], text=True, timeout=budget()).strip()
    if chip != 'Apple M1': raise RuntimeError('Actual proper-host Apple M1 required')
    processes = process_rows(budget())
    owned = owned_members(processes, child, known if known is not None else {})
    for name, app in ready['installed_apps'].items():
        manifest = Path(app['manifest'])
        if not manifest.is_file() or sha(manifest) != app['sha256']:
            raise RuntimeError('Installed app absent or changed: '+name)
        if any('/'+name.lower()+'/contents/macos/' in row['command'].lower() for row in processes.values()):
            raise RuntimeError('Installed Cara app opened: '+name)
        lock = Path(app['user_dir']).expanduser()/'.gameplay.lock'
        if lock.exists():
            with lock.open('rb') as stream: fcntl.flock(stream, fcntl.LOCK_EX | fcntl.LOCK_NB)
    conflicts = [(pid,row['command']) for pid,row in processes.items()
                 if pid not in owned and FOREIGN.fullmatch(Path(row['command']).name)]
    if conflicts: raise RuntimeError('Foreign compiler/profiler/emulator: '+repr(conflicts))
    rss = sum(processes[pid]['rss'] for pid in owned)+processes.get(os.getpid(),{}).get('rss',0)
    if rss > RSS_LIMIT: raise RuntimeError('Sampled owned+supervisor RSS exceeds3GiB')
    for location in (HERE, Path(ready['engine_source']), Path(ready['build_dir'])):
        if shutil.disk_usage(location).free < MIN_FREE:
            raise RuntimeError('Less than4GiB free build/archive disk: '+str(location))
    return processes, owned, rss

def cleanup(child, known, receipt):
    deadline = time.monotonic()+30
    def snapshot():
        budget = min(2, deadline-time.monotonic())
        if budget <= 0: raise TimeoutError('Owned component cleanup exceeded30s')
        return process_rows(budget)
    for sig in (signal.SIGTERM, signal.SIGKILL):
        processes = snapshot(); owned = owned_members(processes,child,known)
        groups = {processes[pid]['group'] for pid in owned}
        if group_alive(child.pid): groups.add(child.pid)
        for group in groups:
            current = {pid for pid,row in processes.items() if row['group']==group}
            if not current: continue
            if not current <= owned:
                receipt.setdefault('unsafe_cleanup_groups',[]).append(group); continue
            try:
                os.killpg(group,sig);receipt['cleanup'].append({'group':group,'signal':sig.name})
            except ProcessLookupError: pass
        until = min(deadline,time.monotonic()+2)
        while time.monotonic()<until:
            child.poll();processes=snapshot();owned=owned_members(processes,child,known)
            if not owned and not group_alive(child.pid): break
            time.sleep(.05)
    try: child.wait(timeout=max(.01,min(1,deadline-time.monotonic())));receipt.update(exit=child.returncode,reaped=True)
    except subprocess.TimeoutExpired: receipt['reaped']=False
    processes=snapshot();owned=owned_members(processes,child,known)
    receipt['owned_remaining']=sorted(owned)
    receipt['group_empty']=not owned and not group_alive(child.pid)

def phase(spec, ready, out):
    guard(ready)
    receipt={'passed':False,'argv':spec['argv'],'kind':spec['kind'],'checks':1,'cleanup':[],
             'timeout_seconds':spec['timeout_seconds'],'combined_log_limit_bytes':LOG_LIMIT,
             'sampled_rss_limit_bytes':RSS_LIMIT,'rss_scope':'Polled owned process tree plus supervisor; not hard memory proof'}
    child=None;known={};selector=selectors.DefaultSelector();begin=time.monotonic();count=0
    name=spec['name']
    env={key:value for key,value in os.environ.items()
         if not key.startswith(('CARA_','DYLD_','MTL_')) and key not in
         ('CPATH','CPLUS_INCLUDE_PATH','C_INCLUDE_PATH','OBJC_INCLUDE_PATH','LIBRARY_PATH')}
    env.update(ready['build_environment']);env.update(spec.get('env',{}));env['PYTHONDONTWRITEBYTECODE']='1'
    try:
        child=subprocess.Popen(spec['argv'],cwd=ready['engine_source'],env=env,stdin=subprocess.DEVNULL,
                               stdout=subprocess.PIPE,stderr=subprocess.STDOUT,start_new_session=True)
        receipt['pid']=child.pid;os.set_blocking(child.stdout.fileno(),False)
        selector.register(child.stdout,selectors.EVENT_READ)
        deadline=time.monotonic()+spec['timeout_seconds']
        with (out/(name+'.log')).open('xb') as log:
            while selector.get_map() or child.poll() is None:
                _,_,rss=guard(ready,child,known,deadline);receipt['checks']+=1
                receipt['peak_observed_aggregate_rss_bytes']=max(rss,receipt.get('peak_observed_aggregate_rss_bytes',0))
                if time.monotonic()>deadline:raise TimeoutError(name+' active deadline exceeded')
                for key,_ in selector.select(min(.2,max(0,deadline-time.monotonic()))):
                    data=os.read(key.fd,65536)
                    if not data:selector.unregister(key.fileobj);continue
                    if count+len(data)>LOG_LIMIT:
                        log.write(data[:LOG_LIMIT-count]);count=LOG_LIMIT
                        raise RuntimeError(name+' combined log exceeded8MiB')
                    log.write(data);count+=len(data)
        child.wait(timeout=1)
        _,owned,_=guard(ready,child,known,deadline)
        if child.returncode!=0 or owned or group_alive(child.pid):raise RuntimeError(name+' exit/owned-group failure')
        receipt.update(passed=True,exit=child.returncode,reaped=True,group_empty=True,log_bytes=count)
    except BaseException as error:receipt['error']=repr(error)
    finally:
        selector.close()
        try:
            if child is not None and not receipt['passed']:cleanup(child,known,receipt)
        except BaseException as error:receipt.update(cleanup_error=repr(error),passed=False,group_empty=False)
        finally:
            if child is not None and child.stdout:child.stdout.close()
            receipt['known_process_births']=known
            receipt['wall_seconds_including_cleanup']=time.monotonic()-begin
            write(out/(name+'.json'),receipt)
    if not receipt['passed']:raise RuntimeError(name+' failed; preserve/no retry')
    return receipt

def contains(path, needle):
    tail=b''
    with Path(path).open('rb') as stream:
        for block in iter(lambda:stream.read(2**20),b''):
            data=tail+block
            if needle in data:return True
            tail=data[-max(0,len(needle)-1):]
    return False

def main():
    ready_path=HERE/'ENGINE-BUILD-READY.json';ready=json.loads(ready_path.read_text())
    assert json.loads((HERE/'ENGINE-BUILD-RELEASE.json').read_text())=={'released':True,'source_ready_sha256':sha(ready_path)}
    assert sha(Path(__file__))==ready['runner_sha256']
    source=Path(ready['engine_source']);build=Path(ready['build_dir'])
    out=HERE/'engine-build-attempt-1';out.mkdir()
    report={'passed':False,'source_ready_sha256':sha(ready_path),'stages':[],
            'scope':'ONE private3file source integration and existing incremental Metal+GL builds; no install/native/seed/public/default changes'}
    try:
        deadline=[time.monotonic()+180];last=[0.0]
        def pulse():
            if time.monotonic()>deadline[0]:raise TimeoutError('Build preparation/inventory exceeded180s')
            if time.monotonic()-last[0]>=.5:guard(ready,deadline=deadline[0]);last[0]=time.monotonic()
        guard(ready,deadline=deadline[0])
        for name,want in ready['bound_files'].items():assert sha(name,pulse)==want,name
        draft=json.loads((HERE/'SOURCE-DRAFT.json').read_text())
        gate=json.loads((HERE/'COMPONENT-GATE.json').read_text())
        assert gate['passed'] and gate['candidate_source_draft_sha256']==sha(HERE/'SOURCE-DRAFT.json')
        assert ready['source_draft_sha256']==sha(HERE/'SOURCE-DRAFT.json')
        assert draft['parent']==ready['engine_revision']
        assert len(draft['files'])==3
        sequence=[0]
        def run(name,argv,seconds=30):
            receipt=phase({'name':name,'kind':'PRIVATE_BUILD_OR_READONLY_AUDIT','argv':list(map(str,argv)),
                           'timeout_seconds':seconds},ready,out)
            report['stages'].append({'name':name,'receipt_sha256':sha(out/(name+'.json'))})
            write(out/'RESULT.json',report)
            return (out/(name+'.log')).read_text().strip()
        def git(*args):
            name='git-'+str(sequence[0]);sequence[0]+=1
            return run(name,['/usr/bin/git','-c','core.hooksPath=/dev/null',
                             '-c','commit.gpgsign=false','-c','user.name=Cara private performance',
                             '-c','user.email=local@cara.invalid',*args])
        assert git('rev-parse','HEAD')==ready['engine_revision']
        assert not git('status','--porcelain','--untracked-files=normal')
        assert not git('for-each-ref','--format=%(refname)','refs/heads/'+ready['branch'])
        for name,pair in draft['files'].items():
            target=source/name
            assert (sha(target,pulse)==pair['before']) if pair['before'] else not target.exists()
            assert sha(HERE/'production-overlay'/name,pulse)==pair['after']
        # Preserve actual current products BEFORE source/branch/build mutation.
        archive=out/'retained-680a138';archive.mkdir();copied={};totals={'bytes':0,'files':0}
        def copy_file(old,new):
            old,new=Path(old),Path(new);new.parent.mkdir(parents=True,exist_ok=True)
            size=old.stat().st_size;totals['bytes']+=size;totals['files']+=1
            if totals['bytes']>1024**3 or totals['files']>10000:raise RuntimeError('Archive bound exceeded')
            with old.open('rb') as src,new.open('xb') as dst:
                for block in iter(lambda:src.read(2**20),b''):dst.write(block);pulse()
            shutil.copystat(old,new)
            digest=sha(new,pulse);assert digest==sha(old,pulse)
            copied[str(new.relative_to(archive))]=digest
            return str(new)
        for relative in ready['archive_files']:
            copy_file(build/relative,archive/relative)
        shutil.copytree(build/'bin/cara-metal-rom.app',archive/'bin/cara-metal-rom.app',
                        copy_function=copy_file,symlinks=True)
        for label,item in ready['original_binaries'].items():
            path=archive/Path(item['path']).relative_to(build)
            assert sha(path,pulse)==item['sha256']
        old_header=archive/ready['fingerprint_header_relative']
        old_fp=re.fullmatch(r'#define CARA_STATE_FINGERPRINT "([a-f0-9]{64})"\s*',old_header.read_text())[1]
        assert old_fp==ready['original_fingerprint']
        old_libraries=json.loads((archive/'native-metal-audit.json').read_text())['runtime_metal_libraries']
        for name,want in old_libraries.items():assert sha(archive/'bin/cara-metal-rom.app/Contents/Resources'/name,pulse)==want
        symlinks={}
        app=build/'bin/cara-metal-rom.app'
        for entry in app.rglob('*'):
            if entry.is_symlink():
                relative=entry.relative_to(build);target=archive/relative
                assert target.is_symlink() and os.readlink(target)==os.readlink(entry)
                symlinks[str(relative)]=os.readlink(entry);pulse()
        assert symlinks == ready['original_app_symlinks']
        write(out/'ARCHIVE.json',{'passed':True,'files':copied,'symlinks':symlinks,'totals':totals,'original_fingerprint':old_fp})
        report['archive_sha256']=sha(out/'ARCHIVE.json')
        git('switch','-c',ready['branch'])
        patch=HERE/'production-candidate.patch';git('apply','--check',patch);git('apply',patch)
        assert set(git('diff','--name-only').splitlines())=={n for n,v in draft['files'].items() if v['before']}
        for name,pair in draft['files'].items():assert sha(source/name,pulse)==pair['after']
        git('add','--',*draft['files'])
        git('commit','-m','Private published display and texture-copy buffer leases')
        revision=git('rev-parse','HEAD');assert git('rev-parse','HEAD^')==ready['engine_revision']
        assert set(git('diff-tree','--no-commit-id','--name-only','-r','HEAD').splitlines())==set(draft['files'])
        assert not git('status','--porcelain','--untracked-files=normal')
        report['revision']=revision;report['files']=draft['files'];write(out/'APPLIED-SOURCE.json',report)
        run('metal-build',ready['metal_build_argv'],600)
        run('gl-build',ready['gl_build_argv'],420)
        run('gl-sign',['/usr/bin/codesign','--force','--sign','-',
                       '--entitlements',build/'native-metal-jit-entitlements.plist',build/'bin/cara'],30)
        run('gl-sign-verify',['/usr/bin/codesign','--verify','--strict',build/'bin/cara'],30)
        run('metal-sign-verify',['/usr/bin/codesign','--verify','--strict',build/'bin/cara-metal-rom.app'],30)
        run('gl-audit',ready['gl_audit_argv'],60)
        metal=json.loads((build/'native-metal-audit.json').read_text())
        gl=json.loads((build/'native-cpu-jit-audit.json').read_text())
        assert metal['source_revision']==gl['source_revision']==revision
        assert not metal['tracked_source_modified']
        assert metal['cpu_jit_enabled'] and not metal['shader_jit_enabled']
        assert gl['jit_enabled'] and not gl['shader_jit_enabled']
        assert metal['runtime_shader_compilers']==ready['original_runtime_shader_compilers']
        assert metal['runtime_metal_libraries']==old_libraries
        for name,want in old_libraries.items():assert sha(build/'bin/cara-metal-rom.app/Contents/Resources'/name)==want
        binaries={'metal':build/'bin/cara-metal-rom.app/Contents/MacOS/cara-metal-rom','gl':build/'bin/cara'}
        for label,binary in binaries.items():assert sha(binary)==({'metal':metal,'gl':gl}[label]['binary_sha256'])
        header=build/ready['fingerprint_header_relative']
        fp=re.fullmatch(r'#define CARA_STATE_FINGERPRINT "([a-f0-9]{64})"\s*',header.read_text())[1]
        assert fp!=old_fp and all(contains(path,fp.encode()) for path in binaries.values())
        for marker in ready['required_metal_markers']:assert contains(binaries['metal'],marker.encode()),marker
        deps=run('lane-dependencies',ready['lane_dependencies_argv'],30)
        assert 'pica_metal_published_buffer_lease.h' in deps
        verify=build/'CMakeFiles/VerifyGlobs.cmake';assert 'pica_metal_published_buffer_lease.h' in verify.read_text()
        assert sha(Path(ready['lane_object']))!=ready['old_lane_object_sha256']
        cache=(build/'CMakeCache.txt').read_text()
        for key,value in ready['required_cmake_values'].items():
            assert re.search(r'^'+re.escape(key)+r':[^=]+=([^\s]+)$',cache,re.M)[1]==value,key
        deadline[0]=time.monotonic()+180;last[0]=0.0
        for name,pair in draft['files'].items():assert sha(source/name,pulse)==pair['after']
        assert not git('status','--porcelain','--untracked-files=normal')
        guard(ready)
        report.update(passed=True,metal=metal,gl=gl,generated_fingerprint=fp,
                      generated_header_sha256=sha(header),runtime_gpu_libraries_byteequal=True,
                      new_helper_actual_dependency=True,install_released=False,native_released=False)
    except BaseException as error:report['error']=repr(error)
    finally:write(out/'RESULT.json',report)
    print(json.dumps(report));return 0 if report['passed'] else 1

if __name__=='__main__':
    def interrupted(sig,_):raise RuntimeError('Engine build interrupted '+str(sig))
    for sig in (signal.SIGTERM,signal.SIGHUP):signal.signal(sig,interrupted)
    sys.exit(main())
