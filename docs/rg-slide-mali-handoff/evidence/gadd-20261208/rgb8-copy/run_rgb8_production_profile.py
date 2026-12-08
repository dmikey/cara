"""One fresh, checked, 721-refresh private replay. No retry or public app mutation."""
from pathlib import Path
import subprocess,time,json,re,hashlib,configparser,sys

HERE=Path(__file__).resolve().parent
ADB='/Volumes/Fast/CaraBuild/cara-slide-main-profile-20261208/tools/platform-tools/adb'
DEVICE='RGSLD005271591';PKG='org.cara.emu.debug'
ROOT='/sdcard/Android/data/'+PKG+'/files'
case=sys.argv[1]
policy=int(sys.argv[2]);mode=sys.argv[3]
assert policy==1 and mode=='diagnostic'
assert re.fullmatch(r'[A-Z][0-9]',case)
assert case=='R4'
decision=json.loads((HERE/'RGB8-TIMING-DECISION.json').read_text());assert decision['valid_quartet'] and not decision['adopt']
assert json.loads((HERE/'RGB8-PAIR-GATE.json').read_text())['passed']
assert json.loads((HERE/'RGB8-BINARY.json').read_text())['passed']
out=HERE/case;out.mkdir(exist_ok=False)
commands=[];children=[];collector=None;native_pid=None
report={'passed':False,'case':case,'purpose':'production-like RGB8 owner/presenter CPU/offCPU+GPU pressure diagnostic; not performance retry '+mode,'policy':policy,'mode':mode,'commands':commands}

def command(args,label,timeout=30):
    start=time.monotonic();r=subprocess.run([str(x) for x in args],capture_output=True,timeout=timeout)
    commands.append({'label':label,'returncode':r.returncode,'seconds':time.monotonic()-start})
    (out/(label+'.stdout')).write_bytes(r.stdout);(out/(label+'.stderr')).write_bytes(r.stderr)
    if r.returncode:raise RuntimeError(label+' failed: '+r.stderr.decode(errors='replace')[:400])
    return r.stdout.decode(errors='replace').strip()

def shell(s,label,timeout=30):return command([ADB,'-s',DEVICE,'shell',s],label,timeout)
def write(): (out/'RECEIPT.json').write_text(json.dumps(report,indent=2))

try:
    assert shell('getprop ro.product.model','model')=='RG Slide'
    shell('am force-stop '+PKG,'stop-owned-package')
    expected=json.loads((HERE/'RGB8-GADD-READY.json').read_text())
    seed=ROOT+'/rgb8-gadd-seed'
    source=seed if shell('test -d '+seed+' && echo YES || echo NO','seed-exists')=='YES' else ROOT+'/cara-emu'
    state='/states/0004000000055F00.01.carastate'
    assert shell('sha256sum '+source+state,'seed-state-hash').split()[0]==expected['sha256']
    if source!=seed:
        shell('test ! -e '+seed+' && mv '+source+' '+seed,'freeze-seed')
    elif shell('test -e '+ROOT+'/cara-emu && echo YES || echo NO','current-exists')=='YES':
        shell('test ! -e '+ROOT+'/before-'+case+' && mv '+ROOT+'/cara-emu '+ROOT+'/before-'+case,'preserve-previous')
    shell('test ! -e '+ROOT+'/cara-emu && cp -R '+seed+' '+ROOT+'/cara-emu','clone-seed')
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
    c=configparser.ConfigParser();c.read(HERE/'rgb8-seed.ini')
    c['Debug']['profile_replay_slot']='1';c['Debug']['profile_replay_stop']='721'
    c['Debug']['diagnostic_lcd_frames']=''
    c['Debug']['color_fill_framebuffer']='False'
    c['Debug']['trace_framebuffer_transitions']='False'
    c['Debug']['depth_only_framebuffer']='False'
    c['Debug']['atlas_draw_framebuffer_cache']='False'
    c['Debug']['retain_readonly_color']='False'
    c['Debug']['noop_color_dce']='False'
    c['Debug']['retain_color_no_images']='True'
    c['Debug']['idle_window_poll']='True'
    c['Debug']['gles_copy_image_rgb8']='True' if policy else 'False'
    c['Debug']['gles_copy_image_census']='True' if mode=='correctness' else 'False'
    c['Debug']['trace_gles_boundary_waits']='False'
    c['Debug']['trace_gles_swap_timing']='False'
    c['Debug']['state_apply_cpu_profile']='False'
    c['Debug']['profile_frames_only']='True'
    c['Debug']['trace_renderer_timing']='False'
    c['Debug']['trace_render_phases']='False'
    c['Debug']['trace_cpu_categories']='False'
    c['Debug']['trace_gles_debug']='False'
    if mode in ('quiet','census'):c['Debug']['diagnostic_lcd_frames']=''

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
        assert collector.poll() is None,'Collector exited unexpectedly'
        assert log.stat().st_size<16*1024*1024,'Log cap exceeded'
        text=log.read_text(errors='replace')
        relevant=[line for line in text.splitlines() if re.match(r'^\s*[\d.]+\s+'+native_pid+r'\s+',line)]
        errors=[x for x in relevant if 'load_failed' in x or 'FATAL EXCEPTION' in x or 'CaraReplay: run_error ' in x or 'showMessageDialog:' in x or 'CaraReplay: guest_shutdown ' in x]
        if errors:raise RuntimeError('Native stopped before measurement: '+errors[0])
        if not observed:
            matches=[re.match(r'^\s*[\d.]+\s+\d+\s+(\d+).*CaraPerf: '+('frame_only')+r' end=121 ',x) for x in relevant]
            matches=[x for x in matches if x]
            if matches:
                tid=matches[0][1];report['owner_tid']=int(tid)
                assert any('CaraReplay: load_ok slot=1 frame=0 engine='+expected['engine'] in x for x in relevant)
                # Correctness and timing cases have no external observers.
                observed=True;write()
        if observed and not observer_started and any('CaraPerf: frame_only end=241 ' in x for x in relevant):
            for label,args in [
                ('offcpu-record',[ADB,'-s',DEVICE,'shell','simpleperf','record','--app',PKG,'-t',tid+','+native_pid,'-e','cpu-clock','-f','199','--trace-offcpu','--call-graph','dwarf,8192','--duration','8','--clockid','monotonic','--keep-failed-unwinding-result','--no-callchain-joiner','--size-limit','32M','-o','/data/local/tmp/cara-gadd-R4.perf.data']),
                ('gpu-counters',[ADB,'-s',DEVICE,'shell','/data/local/tmp/cara-budget-mali-sample','8','100'])]:
                f=(out/(label+'.txt')).open('wb');e=(out/(label+'.stderr')).open('wb')
                child=subprocess.Popen(args,stdout=f,stderr=e,start_new_session=True);children.append((label,child,f,e))
            observer_started=True;report['observer_start_after_refresh']=241;write()
        for label,child,f,e in children:
            assert (out/(label+'.txt')).stat().st_size<4*1024*1024,'observer output cap'
        if any('CaraReplay: stop frame=721 loaded=1' in x for x in relevant):break
        time.sleep(.1)
    else:raise RuntimeError('Replay deadline exceeded')
    assert observed,'Did not observe first post-load window'
    report['duration_to_stop_seconds']=time.monotonic()-start
    for label,child,f,e in children:
        rc=child.wait(timeout=20);f.close();e.close();assert rc==0,label+' exited '+str(rc)
    assert observer_started
    command([ADB,'-s',DEVICE,'pull','/data/local/tmp/cara-gadd-R4.perf.data',out/'perf.data'],'pull-offcpu')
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
    stat=shell('run-as '+PKG+' cat /proc/'+native_pid+'/stat','postexit-process-stat')
    fields=stat[stat.rfind(')')+2:].split()
    ticks_per_second=int(shell('getconf CLK_TCK','process-clock-ticks'))
    assert ticks_per_second>0 and len(fields)>20
    report['process_lifetime_cpu_ticks']={'user':int(fields[11]),'system':int(fields[12]),'clock_ticks_per_second':ticks_per_second,'start_tick':int(fields[19])}
    report['process_lifetime_cpu_seconds']=(int(fields[11])+int(fields[12]))/ticks_per_second

    for frame in ([120,240,480,720] if mode=='correctness' else []):
        for suffix in ['json','rgba']:
            name='frame-'+str(frame)+'.'+suffix
            command([ADB,'-s',DEVICE,'pull',ROOT+'/cara-emu/proof-captures/'+name,out/name],'pull-'+name)
        assert (out/('frame-'+str(frame)+'.rgba')).stat().st_size==768000
    # Quiet arms have no external CPU or GPU observer.
    assert shell('sha256sum '+seed+state,'final-seed-hash').split()[0]==expected['sha256']
    for directory in ['nand','sdmc','sysdata']:
        manifest=shell('find '+ROOT+'/cara-emu/'+directory+' -type f -exec sha256sum {} \;','guest-files-'+directory)
        (out/('guest-files-'+directory+'.json')).write_text(json.dumps(sorted([line.replace(ROOT+'/cara-emu/','') for line in manifest.splitlines()]),indent=2))
    if mode=='correctness':
        for name in ['gles-copy-requests.json','gles-copy-census.json']:
            command([ADB,'-s',DEVICE,'pull',ROOT+'/cara-emu/log/'+name,out/name],'pull-'+name)
            assert 0 < (out/name).stat().st_size < 4*1024*1024
        assert 'copy_request export_failed' not in full and 'copy_census export_failed' not in full
    if mode=='quiet':
        import importlib.util
        reader_path='/Volumes/Fast/GPT/cara-slide-gadd-state-cost-20261208/cara/docs/rg-slide-mali-handoff/read-frame-samples-v2.py'
        spec=importlib.util.spec_from_file_location('reader',reader_path);reader=importlib.util.module_from_spec(spec);spec.loader.exec_module(reader)
        measurement=reader.read_frames(log.read_text(),int(native_pid),int(tid))
        (out/'MEASUREMENT-GATE.json').write_text(json.dumps(measurement,indent=2))
    report['passed']=True
except Exception as exc:
    report['error']=repr(exc)
    try:
        # Preserve the actual error UI before closing only this test package.
        time.sleep(.5)
        r=subprocess.run([ADB,'-s',DEVICE,'exec-out','screencap','-p'],capture_output=True,timeout=10)
        if r.returncode==0:(out/'failure-screen.png').write_bytes(r.stdout)
        command([ADB,'-s',DEVICE,'logcat','-d','-v','threadtime','--pid='+str(native_pid)],'full-pid-log')
    except Exception as capture_error:report['failure_capture_error']=repr(capture_error)
finally:
    for label,child,f,e in children:
        if child.poll() is None:child.terminate()
        try:child.wait(timeout=3)
        except subprocess.TimeoutExpired:child.kill();child.wait(timeout=3)
        f.close();e.close()
    if collector is not None:
        if collector.poll() is None:collector.terminate()
        try:collector.wait(timeout=3)
        except subprocess.TimeoutExpired:collector.kill();collector.wait(timeout=3)
        handle.close()
    # Package is task-owned even if post-launch PID acquisition failed.
    try:
        shell('am force-stop '+PKG,'close-owned-cached-process')
        assert shell('pidof '+PKG+' || true','confirm-owned-package-closed')=='', 'Owned process remains'
    except Exception as exc:report['cleanup_error']=repr(exc)
    write()
print(json.dumps({k:v for k,v in report.items() if k!='commands'},indent=2))
sys.exit(0 if report['passed'] and not report.get('cleanup_error') else 1)
