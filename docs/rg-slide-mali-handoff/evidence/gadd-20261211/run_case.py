"""One fresh, checked, 721-refresh private replay. No retry or public app mutation."""
from pathlib import Path
import subprocess,time,json,re,hashlib,configparser,sys,os,signal,tempfile,importlib.util,traceback
sys.dont_write_bytecode=True

HERE=Path(__file__).resolve().parent
ADB='/Volumes/Fast/CaraBuild/cara-slide-main-profile-20261208/tools/platform-tools/adb'
DEVICE='RGSLD005271591';PKG='org.cara.emu.debug'
ROOT='/sdcard/Android/data/'+PKG+'/files'
case=sys.argv[1]
policy=int(sys.argv[2]);mode=sys.argv[3]
assert mode=='diagnostic' and (case,policy)==('CP2',1)
ready_bytes=(HERE/'SOURCE-READY.json').read_bytes()
ready=json.loads(ready_bytes)
for filename,digest in ready['files'].items():
    assert Path(filename).name==filename
    assert hashlib.sha256((HERE/filename).read_bytes()).hexdigest()==digest,'Bound source changed: '+filename
for filename,digest in ready['external_files'].items():
    assert Path(filename).is_absolute()
    assert hashlib.sha256(Path(filename).read_bytes()).hexdigest()==digest,'External source changed: '+filename
ready_hash=hashlib.sha256(ready_bytes).hexdigest()
release=json.loads((HERE/'RELEASE.json').read_text())
assert release['released'] is True and release['source_ready_sha256']==ready_hash
assert release['host_slot']=='MALI_ONLY' and release['review_passed'] is True
assert release['supervisor_pid']==os.getppid()
assert release['monitor_guard_sha256']==hashlib.sha256((HERE/'monitor_guard.py').read_bytes()).hexdigest()
assert Path(release['monitor_guard_path'])==HERE/'.host-monitor-CP2.lock'
now=time.clock_gettime(time.CLOCK_MONOTONIC)
assert release['clock']=='HOST_CLOCK_MONOTONIC' and 0<release['expires_monotonic']-now<=1800
spec=importlib.util.spec_from_file_location('owned_host',Path('/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-parallel-resume-20261207/build-prep/owned.py'))
owned_host=importlib.util.module_from_spec(spec);spec.loader.exec_module(owned_host)
sys.path.insert(0,str(HERE))
import monitor_guard
monitor_guard.install(owned_host,release['monitor_guard_path'])
def host_quiet():owned_host.quiet(os.getsid(0))
host_quiet()
assert json.loads((HERE/'STABLE-SUBRECT-TIMING-DECISION.json').read_text())['valid_quartet']
assert not json.loads((HERE/'STABLE-SUBRECT-TIMING-DECISION.json').read_text())['adopt']
assert json.loads((HERE/'STABLE-SUBRECT-PAIR-GATE.json').read_text())['passed']
assert json.loads((HERE/'STABLE-SUBRECT-BINARY.json').read_text())['passed']

out=HERE/case;out.mkdir(exist_ok=False)
commands=[];children=[];collector=None;native_pid=None
report={'passed':False,'case':case,'purpose':'Canonical backing all-thread CPU/scheduler diagnostic; not quiet performance retry '+mode,'policy':policy,'mode':mode,'commands':commands}

def members(sid):
    with tempfile.TemporaryFile() as f:
        q=subprocess.Popen(['/bin/ps','-axo','pid=,pgid='],stdout=f,stderr=subprocess.STDOUT)
        try:q.wait(timeout=5)
        except subprocess.TimeoutExpired:q.kill();q.wait(timeout=3);raise
        assert q.returncode==0 and f.tell()<=2**20
        f.seek(0);rows=f.read().decode().splitlines()
    result=[]
    for row in rows:
        pid,pgid=map(int,row.split())
        try:
            if os.getsid(pid)==sid:result.append((pid,pgid))
        except ProcessLookupError:pass
    return result

def stop_owned(q):
    # Session identity survives leader reap; never signal a foreign/reused group.
    steps=[]
    for sig in [signal.SIGTERM,signal.SIGKILL]:
        live=members(q.pid)
        if not live and q.poll() is not None:break
        for group in sorted({g for _,g in live}):
            if not any(g==group for _,g in members(q.pid)):continue
            try:os.killpg(group,sig);steps.append([sig.name,group])
            except ProcessLookupError:pass
        deadline=time.monotonic()+3
        while time.monotonic()<deadline:
            if q.poll() is not None and not members(q.pid):break
            time.sleep(.1)
    q.wait(timeout=3)
    assert not members(q.pid),'Owned process descendants survived'
    return steps

def command(args,label,timeout=30,check_host=True):
    start=time.monotonic();path=out/(label+'.stdout');q=None;failure=None;steps=[]
    with path.open('xb') as f:
        try:
            q=subprocess.Popen([str(x) for x in args],stdout=f,stderr=subprocess.STDOUT,start_new_session=True)
            pulse=0
            while q.poll() is None:
                assert path.stat().st_size<=2**20,'Combined command output cap'
                assert time.monotonic()-start<timeout,'Command timeout'
                if check_host and time.monotonic()>=pulse:host_quiet();pulse=time.monotonic()+.5
                time.sleep(.05)
            assert path.stat().st_size<=2**20,'Combined command output cap'
            assert q.returncode==0,label+' exit '+str(q.returncode)
            assert not members(q.pid),'Command left owned descendants'
        except BaseException as exc:failure=repr(exc)
        finally:
            if q is not None:
                try:steps=stop_owned(q)
                except BaseException as exc:failure=(failure or '')+'; cleanup '+repr(exc)
    commands.append({'label':label,'returncode':q.returncode if q else None,'seconds':time.monotonic()-start,'failure':failure,'owned_cleanup':steps})
    if failure:raise RuntimeError(label+': '+failure)
    return path.read_text(errors='replace').strip()

def shell(s,label,timeout=30,check_host=True):return command([ADB,'-s',DEVICE,'shell',s],label,timeout,check_host)
def write():(out/'RECEIPT.json').write_text(json.dumps(report,indent=2)+'\n')

journal={'original_active':False,'previous_moved':False,'previous_move_intent':False,'clone_started':False,'clone_completed':False,'original_config_sha256':None}
report['mutation_journal']=journal
last_device_check=0
cleanup_errors=[]

try:
    assert shell('getprop ro.product.model','model')=='RG Slide'
    assert shell('pidof org.cara.emu org.cara.emu.malipreview org.cara.emu.maliissue353 || true','other-Cara-quiet')==''
    installed=shell('pm path '+PKG,'installed-apk-path')
    assert installed.startswith('package:') and len(installed.splitlines())==1
    installed=installed[len('package:'):]
    assert shell('sha256sum '+installed,'installed-apk-sha256').split()[0]=='72a36c5fa7cba77e06b58b014c261601d6daed64e3dd876150571faadf89ed0d'
    shell('am force-stop '+PKG,'stop-owned-package')
    expected=json.loads((HERE/'STABLE-SUBRECT-GADD-READY.json').read_text())
    active=ROOT+'/cara-emu'
    previous=ROOT+'/before-'+case
    seed=ROOT+'/stable-subrect-gadd-seed'
    journal['original_active']=shell('test -e '+active+' && echo YES || echo NO','original-active-exists')=='YES'
    assert shell('test ! -e '+previous+' && test ! -e '+ROOT+'/after-'+case+' && echo CLEAR','mutation-destinations-clear')=='CLEAR'
    if journal['original_active']:
        journal['original_config_sha256']=shell('sha256sum '+active+'/config/config-mmj.ini','original-config-sha256').split()[0]
    write()
    assert shell('test -d '+seed+' && echo YES || echo NO','seed-exists')=='YES'
    source=seed
    state='/states/0004000000055F00.01.carastate'
    assert shell('sha256sum '+source+state,'seed-state-hash').split()[0]==expected['sha256']
    if source!=seed:
        shell('test ! -e '+seed+' && mv '+source+' '+seed,'freeze-seed')
    elif shell('test -e '+ROOT+'/cara-emu && echo YES || echo NO','current-exists')=='YES':
        journal['previous_move_intent']=True;write()
        shell('test ! -e '+previous+' && mv '+active+' '+previous,'preserve-previous')
        journal['previous_moved']=True;write()
    journal['clone_started']=True;write()
    shell('test ! -e '+active+' && cp -R '+seed+' '+active,'clone-seed')
    journal['clone_completed']=True;write()
    # cp preserves app-private directory mode but changes its owner to shell.
    # Preserve all copied proof bytes; let the actual app UID own new output.
    proof=ROOT+'/cara-emu/proof-captures'
    shell('test ! -e '+ROOT+'/cara-emu/proof-captures-from-seed && mv '+proof+' '+ROOT+'/cara-emu/proof-captures-from-seed','preserve-copied-proofs')
    shell('run-as '+PKG+' mkdir '+proof,'create-app-owned-proof-directory')
    assert shell('run-as '+PKG+' sh -c "test -w '+proof+' && echo WRITABLE"','capture-directory-writable')=='WRITABLE'

    logs=ROOT+'/cara-emu/log'
    shell('test ! -e '+ROOT+'/cara-emu/log-from-seed && mv '+logs+' '+ROOT+'/cara-emu/log-from-seed','preserve-copied-logs')
    shell('run-as '+PKG+' mkdir '+logs,'create-app-owned-log-directory')
    assert shell('run-as '+PKG+' sh -c "test -w '+logs+' && echo WRITABLE"','log-directory-writable')=='WRITABLE'
    assert shell('sha256sum '+ROOT+'/cara-emu'+state,'cloned-state-hash').split()[0]==expected['sha256']
    c=configparser.ConfigParser();c.read(HERE/'stable-subrect-seed.ini')
    c['Debug']['profile_replay_slot']='1';c['Debug']['profile_replay_stop']='721'
    c['Debug']['diagnostic_lcd_frames']='120,720'
    c['Debug']['color_fill_framebuffer']='False'
    c['Debug']['trace_framebuffer_transitions']='False'
    c['Debug']['depth_only_framebuffer']='False'
    c['Debug']['atlas_draw_framebuffer_cache']='False'
    c['Debug']['retain_readonly_color']='False'
    c['Debug']['noop_color_dce']='False'
    c['Debug']['retain_color_no_images']='True'
    c['Debug']['idle_window_poll']='True'
    c['Debug']['gles_copy_image_rgb8']='False'
    c['Debug']['pica_completion_policy_reference']='False'
    c['Debug']['surface_stable_subrect_ties']='True' if policy else 'False'
    c['Debug']['remap_origin_profile']='True'
    c['Debug']['remap_layout_trace']='True'
    c['Debug']['gles_copy_image_census']='False'
    c['Debug']['trace_gles_boundary_waits']='True'
    c['Debug']['trace_gles_swap_timing']='False'
    c['Debug']['state_apply_cpu_profile']='False'
    c['Debug']['profile_frames_only']='False'
    c['Debug']['trace_renderer_timing']='True'
    c['Debug']['trace_render_phases']='True'
    c['Debug']['trace_cpu_categories']='True'
    c['Debug']['trace_gles_debug']='True'

    with (out/'profile.ini').open('w') as f:c.write(f)
    command([ADB,'-s',DEVICE,'push',out/'profile.ini',ROOT+'/cara-emu/config/config-mmj.ini'],'push-config')
    log=out/'logcat.txt';handle=log.open('wb')
    collector=subprocess.Popen([ADB,'-s',DEVICE,'logcat','-v','monotonic','-T','1','-s','CaraStateCPU:I','CaraReplay:I','CaraPerf:I','CaraLCDProof:I','CaraGLES:V','CaraNative:I','cara:I','AndroidRuntime:E','*:S'],stdout=handle,stderr=subprocess.STDOUT,start_new_session=True)
    start=time.monotonic()
    shell('am start -W -n '+PKG+'/org.cara.emu.ui.EmulationActivity --es GamePath '+ROOT+'/darkmoon-private.3ds','launch')
    native_pid=shell('pidof '+PKG,'pid');assert native_pid.isdecimal()
    report['pid']=int(native_pid);report['state']=expected;write()
    observed=False;tid=None;observer_started=False
    while time.monotonic()-start<150:
        host_quiet()
        if time.monotonic()>=last_device_check:
            assert shell('pidof org.cara.emu org.cara.emu.malipreview org.cara.emu.maliissue353 || true','protected-quiet-'+str(len(commands)),10)=='','Protected Cara app appeared'
            last_device_check=time.monotonic()+.5
        assert collector.poll() is None,'Collector exited unexpectedly'
        assert log.stat().st_size<16*1024*1024,'Log cap exceeded'
        text=log.read_text(errors='replace')
        relevant=[line for line in text.splitlines() if re.match(r'^\s*[\d.]+\s+'+native_pid+r'\s+',line)]
        errors=[x for x in relevant if 'load_failed' in x or 'FATAL EXCEPTION' in x or 'CaraReplay: run_error ' in x or 'showMessageDialog:' in x or 'CaraReplay: guest_shutdown ' in x]
        if errors:raise RuntimeError('Native stopped before measurement: '+errors[0])
        if not observed:
            matches=[re.match(r'^\s*[\d.]+\s+\d+\s+(\d+).*CaraPerf: '+('window')+r' end=121 ',x) for x in relevant]
            matches=[x for x in matches if x]
            if matches:
                tid=matches[0][1];report['owner_tid']=int(tid)
                assert any('CaraReplay: load_ok slot=1 frame=0 engine='+expected['engine'] in x for x in relevant)
                # Correctness and timing cases have no external observers.
                observed=True;write()
        at241=any('CaraPerf: window end=241 ' in x for x in relevant)
        if observed and at241 and not observer_started:
            label='offcpu-record'
            args=[ADB,'-s',DEVICE,'shell','simpleperf','record','--app',PKG,'-p',native_pid,'-e','cpu-clock','-f','199','--trace-offcpu','--call-graph','dwarf,8192','--duration','8','--clockid','monotonic','--keep-failed-unwinding-result','--no-callchain-joiner','--size-limit','32M','-o','/data/local/tmp/cara-gadd-'+case+'.perf.data']
            f=(out/(label+'.txt')).open('wb');e=None
            child=subprocess.Popen(args,stdout=f,stderr=subprocess.STDOUT,start_new_session=True);children.append((label,child,f,e))
            observer_started=True;report['observer_after_refresh']=241;report['observer_host_start']=time.monotonic();write()
        for label,child,f,e in children:
            assert (out/(label+'.txt')).stat().st_size<4*1024*1024,'observer output cap'
        if any('CaraReplay: stop frame=721 loaded=1' in x for x in relevant):break
        time.sleep(.1)
    else:raise RuntimeError('Replay deadline exceeded')
    assert observed,'Did not observe first post-load window'
    markers=[x for x in relevant if 'PICA completion policy reference enabled=' in x]
    assert len(markers)==1
    assert re.match(r'^\s*[\d.]+\s+'+native_pid+r'\s+'+tid+r'\s+I CaraPerf: PICA completion policy reference enabled='+'0'+r'$',markers[0])
    stable_markers=[x for x in relevant if 'stable_subrect_ties enabled=' in x]
    assert len(stable_markers)==1 and re.match(r'^\s*[\d.]+\s+'+native_pid+r'\s+'+tid+r'\s+I CaraPerf: stable_subrect_ties enabled='+str(policy)+r'$',stable_markers[0])
    report['duration_to_stop_seconds']=time.monotonic()-start
    for label,child,f,e in children:
        rc=child.wait(timeout=20);f.close();assert rc==0,label+' exited '+str(rc)
        assert not members(child.pid),'Observer host descendants survived'
        assert (out/(label+'.txt')).stat().st_size<=4*2**20
    assert observer_started
    command([ADB,'-s',DEVICE,'pull','/data/local/tmp/cara-gadd-'+case+'.perf.data',out/'perf.data'],'pull-offcpu')
    assert 0<(out/'perf.data').stat().st_size<40*1024*1024
    report['observers_closed']=True
    # Native thread must actually return after its stop request; cached Java PID may persist.
    for _ in range(30):
        gone=shell('run-as '+PKG+' sh -c "test ! -e /proc/'+native_pid+'/task/'+tid+' && echo YES || echo NO"','thread-gone-'+str(_))
        if gone=='YES':break
        time.sleep(.2)
    assert gone=='YES','Native thread did not return'
    report['native_thread_returned']=True
    full=command([ADB,'-s',DEVICE,'logcat','-d','-v','threadtime','--pid='+native_pid],'postexit-full-pid-log')
    assert 'no current context' not in full.lower(),'GL resource cleanup lost current context'
    assert 'FATAL EXCEPTION' not in full and 'Fatal signal ' not in full
    assert 'remap_layout_export ok=1 closed=1 owner_tid='+tid in full
    command([ADB,'-s',DEVICE,'pull',ROOT+'/cara-emu/log/remap-layout.json',out/'remap-layout.json'],'pull-remap-layout')
    assert 0<(out/'remap-layout.json').stat().st_size<4*1024*1024

    stat=shell('run-as '+PKG+' cat /proc/'+native_pid+'/stat','postexit-process-stat')
    fields=stat[stat.rfind(')')+2:].split()
    ticks_per_second=int(shell('getconf CLK_TCK','process-clock-ticks'))
    assert ticks_per_second>0 and len(fields)>20
    report['process_lifetime_cpu_ticks']={'user':int(fields[11]),'system':int(fields[12]),'clock_ticks_per_second':ticks_per_second,'start_tick':int(fields[19])}
    report['process_lifetime_cpu_seconds']=(int(fields[11])+int(fields[12]))/ticks_per_second

    for frame in [120,720]:
        for suffix in ['json','rgba']:
            name='frame-'+str(frame)+'.'+suffix
            command([ADB,'-s',DEVICE,'pull',ROOT+'/cara-emu/proof-captures/'+name,out/name],'pull-'+name)
        assert (out/('frame-'+str(frame)+'.rgba')).stat().st_size==768000
    # Quiet arms have no external CPU or GPU observer.
    assert shell('sha256sum '+seed+state,'final-seed-hash').split()[0]==expected['sha256']
    for directory in ['nand','sdmc','sysdata']:
        manifest=shell('find '+ROOT+'/cara-emu/'+directory+' -type f -exec sha256sum {} \;','guest-files-'+directory)
        (out/('guest-files-'+directory+'.json')).write_text(json.dumps(sorted([line.replace(ROOT+'/cara-emu/','') for line in manifest.splitlines()]),indent=2))
    report['passed']=True
except Exception as exc:
    report['error']=repr(exc)
    report['traceback']=traceback.format_exc()
    report['failure_context']=getattr(exc,'cara_guard_context',{'phase':'runner','pid':os.getpid()})
    try:
        # Bounded binary snapshot, preserved even if command output cap rejects it.
        command([ADB,'-s',DEVICE,'exec-out','screencap','-p'],'failure-screen',10,check_host=False)
        command([ADB,'-s',DEVICE,'logcat','-d','-v','threadtime','--pid='+str(native_pid)],'full-pid-log')
    except Exception as capture_error:report['failure_capture_error']=repr(capture_error)
finally:
    for label,child,f,e in children:
        try:
            steps=stop_owned(child)
            if steps:report.setdefault('forced_host_cleanup',{})[label]=steps
        except BaseException as exc:cleanup_errors.append(label+': '+repr(exc))
        finally:
            f.close()
            if e is not None:e.close()
    if collector is not None:
        try:
            stop_owned(collector)
        except BaseException as exc:cleanup_errors.append('collector: '+repr(exc))
        finally:handle.close()
    try:
        shell('am force-stop '+PKG,'close-owned-cached-process',check_host=False)
        assert shell('pidof '+PKG+' || true','confirm-owned-package-closed',check_host=False)=='','Owned process remains'
    except BaseException as exc:cleanup_errors.append('private stop: '+repr(exc))
    # Each restoration is independent; a reporter/observer failure cannot skip it.
    try:
        # Reconcile remote state after every intended mutation: an ADB failure
        # after mv/cp is indeterminate and never proves the mutation did not happen.
        before_exists=shell('test -e '+ROOT+'/before-'+case+' && echo YES || echo NO','restore-before-exists',check_host=False)=='YES'
        if before_exists:assert journal['previous_move_intent'],'Unexpected preserved root'
        if journal['previous_moved']:assert before_exists,'Preserved original root missing'
        if journal['clone_started']:
            assert shell('pidof '+PKG+' || true','restore-private-closed',check_host=False)==''
            present=shell('test -e '+ROOT+'/cara-emu && echo YES || echo NO','run-root-exists',check_host=False)=='YES'
            if present:shell('test ! -e '+ROOT+'/after-'+case+' && mv '+ROOT+'/cara-emu '+ROOT+'/after-'+case,'preserve-run-root',check_host=False)
        if before_exists:
            shell('test ! -e '+ROOT+'/cara-emu && mv '+ROOT+'/before-'+case+' '+ROOT+'/cara-emu','restore-original-root',check_host=False)
        if journal['original_active']:
            assert shell('sha256sum '+ROOT+'/cara-emu/config/config-mmj.ini','restored-config-sha256',check_host=False).split()[0]==journal['original_config_sha256']
        if not journal['original_active'] and journal['clone_started']:
            assert shell('test ! -e '+ROOT+'/cara-emu && echo ABSENT','restore-original-absence',check_host=False)=='ABSENT'
        report['original_private_root_restored']=True
    except BaseException as exc:cleanup_errors.append('restore: '+repr(exc))
    if cleanup_errors:report['cleanup_error']=cleanup_errors
    write()

print(json.dumps({k:v for k,v in report.items() if k!='commands'},indent=2))
sys.exit(0 if report['passed'] and not report.get('cleanup_error') else 1)
