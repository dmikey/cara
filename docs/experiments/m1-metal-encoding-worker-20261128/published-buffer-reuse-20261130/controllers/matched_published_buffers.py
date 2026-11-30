#!/usr/bin/env python3
"""One reviewed GL/Metal/Metal/GL bracket; no retry or policy relaxation."""
import json,re,signal,sys,time,threading,subprocess,os
from pathlib import Path
import original_user_data
sys.dont_write_bytecode=True
sys.path.insert(0,'/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-m1-jit-metal-current-20261125')
import replay_dual as d
sys.path.insert(0,'/Volumes/Fast/CaraBuild/cara-m1-metal-results-20261127.noindex')
import host_load_observer as host
from task_counter_reader import read_task_counters
from thread_cpu_reader import read_thread_cpu
root=Path(__file__).resolve().parent
source=Path('/Volumes/Fast/CaraBuild/cara-m1-jit-metal-current-20261125')
ready_path=root/'PUBLISHED-BUFFER-SOURCE-READY.json'
ready=d.read(ready_path);release=d.read(root/'PUBLISHED-BUFFER-RELEASE.json')
assert release['released'] is True and release['source_ready_sha256']==d.sha(ready_path)
assert ready['runner_sha256']==d.sha(Path(__file__))
for p,h in ready['harness_hashes'].items():assert d.sha(Path(p))==h
normal_quiet=d.base.quiet;current_case=None;background=[]
def quiet(owned=None):
    normal_quiet(owned)
    for i in range(3 if owned is None else 1):
        if i:time.sleep(3);normal_quiet()
        s=host.snapshot();scored=owned is None or (current_case is not None and
            ((current_case/'guest/frame-2400').is_dir() or
             (current_case/'guest/native-frame-2400.json').is_file()))
        s.update(phase='preflight' if owned is None else 'scored' if scored else 'unscored-startup',case_name=current_case.name if current_case else None)
        background.append(s)
        s['background_allowed_by_user']=True
d.base.quiet=quiet
d.base.ROM=Path(ready['rom']['path']);quiet()
rev,binaries,audits=d.signin(source/'work/m1-jit-dual',source)
assert rev==ready['revision'] and d.sha(d.base.ROM)==ready['rom']['sha256']
identity=d.base.rom_identity();assert list(identity)==ready['rom']['identity']
for k,p in binaries.items():assert d.sha(p)==ready['binaries'][k]['sha256']
for p,h in ready['source_hashes'].items():assert d.sha(source/p)==h
for p,h in ready['gate_hashes'].items():assert d.sha(root/p)==h and d.read(root/p)['passed']
original=d.host_flags
active=False
shared=ready['shared_row_gather']
def flags(*a,**kw):
    env=original(*a,**kw)
    env["CARA_NATIVE_REPLAY_TASK_COUNTERS"]="1"
    env["CARA_NATIVE_REPLAY_THREAD_CPU"]="1"
    if a[0]=='metal':
        env.update(CARA_METAL_GATHER_RESOLVED_ROWS='1',CARA_METAL_GATHER_SHARED_RESOLVED_ROWS=str(int(shared)),CARA_NATIVE_METAL_INHERIT_UI_QOS='1',CARA_METAL_DEDUP_DRAW_PUBLICATIONS='0',CARA_METAL_RETAIN_VERTEX_IMAGES='0',CARA_METAL_VERIFY_RETAINED_VERTEX_IMAGES='0',CARA_METAL_UNTRACKED_UPLOAD_SOURCES='0',CARA_METAL_FUSE_EXACT_COPY_DECODE='0',CARA_METAL_FUSE_COLOR_IMPORT_DRAW='1',CARA_METAL_DEFER_PRIVATE_IMPORT_CACHE_LOOKUP='1',CARA_METAL_KEEP_IMPORT_FOR_PROVEN_DEPTH_CLEAR='1',CARA_METAL_JOIN_COLOR_DEPTH_IMPORT='0',CARA_METAL_LEGACY_DISABLED_QUEUE_SCOPE='1',CARA_METAL_REUSE_RETIRED_PREFIX='0',CARA_METAL_BATCH_WAW_PADDING='0',CARA_METAL_NATIVE_PUBLISH_LEDGER='1',CARA_METAL_TRANSFER_HEAPS='0',CARA_METAL_DEPTH_STAGING_LEASE='0',CARA_METAL_PUBLISHED_BUFFER_REUSE=str(int(active)),CARA_METAL_TRANSFER_ALLOCATION_CENSUS='0',CARA_METAL_TRACE_RAW_COPY_ELIGIBILITY='0',CARA_METAL_TRACE_SUBMISSION_BOUNDARIES='0',CARA_NATIVE_REPLAY_THREAD_CPU='1',CARA_NATIVE_REPLAY_BOUNDARY_SIGNPOSTS='0',CARA_NATIVE_METAL_LATENCY_ACTIVITY='1',CARA_NATIVE_PACING_OBSERVATION='0',CARA_METAL_REUSE_PUBLICATION_COVERAGE='1',CARA_METAL_REPLACE_BOUND_REUSE='0',CARA_METAL_AUTHORITY_PAGE_FILTER='0',CARA_METAL_ENCODER_WORKER='0',CARA_METAL_ENCODER_BATCHED='0',CARA_METAL_ENCODER_COMPACT_POOL='0',CARA_METAL_ENCODER_WORKER_QOS='0',CARA_METAL_ENCODER_PREPARE_INPUTS='0',CARA_METAL_ENCODER_RETIRED_FENCE='0',CARA_METAL_REUSE_VERTEX_BUFFER_BINDINGS='0')
        for k in ['INDEX_SNAPSHOT_PROOF','VERIFY_INDEX_SNAPSHOT_PROOF','REUSE_RAW_RESOLVE_PROOF',
                  'VERTEX_CACHE_ORDERED_EVICTION','REUSE_SAMPLER_BINDINGS',
                  'REUSE_SCAN_STATUS','CACHE_COMPLETED_WRITERS']:env['CARA_METAL_'+k]='0'
        env['CARA_METAL_REUSE_REJECTED_VERTEX_PROBES']='1'
    return env
d.host_flags=flags

class ShutdownWatch:
    def __init__(self, folder):
        self.folder=folder;self.done=threading.Event();self.failed=threading.Event();self.pid=None;self.report={};self.child=None
    def start(self):
        self.original_popen=subprocess.Popen;self.original_quiet=d.base.quiet
        def launch(args,*a,**kw):
            child=self.original_popen(args,*a,**kw)
            if str(args[0])==str(binaries['metal']):self.pid=child.pid
            return child
        def monitored_quiet(pid=None):
            self.original_quiet(pid)
            if self.failed.is_set():raise RuntimeError('Metal post-RESULT shutdown hang; owned sample retained and native stopped')
        subprocess.Popen=launch;d.base.quiet=monitored_quiet
        self.thread=threading.Thread(target=self.collect);self.thread.start()
    def collect(self):
        first=None
        try:
            log=self.folder/'game.log'
            while not self.done.wait(.2):
                text=log.read_text(errors='replace') if log.exists() else ''
                if 'RESULT frames=3000 presented=3000 captured=1' not in text:continue
                if first is None:first=time.monotonic();self.report['terminal_result_seen']=True
                if time.monotonic()-first<8:continue
                assert self.pid is not None
                self.report['native_pid']=self.pid
                with (self.folder/'shutdown-sample.log').open('xb') as stream:
                    self.child=self.original_popen(['/usr/bin/sample',str(self.pid),'3','-file',str(self.folder/'shutdown-sample.txt')],stdout=stream,stderr=subprocess.STDOUT,start_new_session=True)
                    self.report['sampler_pid']=self.child.pid;deadline=time.monotonic()+12
                    while self.child.poll() is None:
                        if self.done.wait(.2):break
                        if time.monotonic()>deadline:raise TimeoutError('Owned post-RESULT sample exceeded12s')
                        p=self.folder/'shutdown-sample.txt'
                        if p.exists() and p.stat().st_size>8*2**20:raise RuntimeError('Post-RESULT sample exceeds8MiB')
                    self.report['sampler_exit']=self.child.poll()
                if not self.done.wait(2):self.failed.set()
                return
        except BaseException as e:self.report['error']=repr(e);self.failed.set()
        finally:
            if self.child is not None:
                for sig in [signal.SIGTERM,signal.SIGKILL]:
                    if not d.base.group_alive(self.child.pid):break
                    try:os.killpg(self.child.pid,sig)
                    except ProcessLookupError:pass
                    try:self.child.wait(timeout=3)
                    except subprocess.TimeoutExpired:pass
                self.child.wait(timeout=4);self.report['sampler_group_empty']=not d.base.group_alive(self.child.pid)
    def finish(self):
        self.done.set();self.thread.join(timeout=20)
        subprocess.Popen=self.original_popen;d.base.quiet=self.original_quiet
        self.report['watcher_stopped']=not self.thread.is_alive()
        d.write(self.folder/'SHUTDOWN-WATCH.json',self.report)
        assert not self.thread.is_alive()

for sig in (signal.SIGTERM,signal.SIGHUP):signal.signal(sig,d.warm.interrupted)
out=root/'published-buffer-matched-1';out.mkdir()
report={'passed':False,'revision':rev,'cases':{},'comparisons':{},'scope':ready['scope'],
        'source_ready_sha256':d.sha(ready_path),'shared_row_gather':shared,'experiment':'One fresh GL/MetalLeaseOFF/ON/ON/OFF/GL; JIT guestCPU100/all4/SDL1x/skip0/pacingON/fixedforeground33. Accepted private imports+Publish ledger remainON; heap/NativeSegments/worker/rejected routesOFF. Exact private published-output buffer leases only, fullrequested zero/originalcopies/kernels/checks unchanged. Positive wholeprocess reuse required before nextcase; selectedsame-renderer pixels/state/work/files exact. No perdrawobserver/profiler. Taskprocess+ownerCPU/tails/drift include anyshiftedwork; wholeprocessfooter not exactROI activation proof, no GPUtime/coldshader/universalclaim'}
data={}
try:
    report['original_user_data_before']=original_user_data.verify(ready,normal_quiet)
    for name,backend,active in [('gl-first','gl',False),('metal-off-1','metal',False),('metal-on-1','metal',True),('metal-on-2','metal',True),('metal-off-2','metal',False),('gl-final','gl',False)]:
        quiet();d.signin(source/'work/m1-jit-dual',source)
        if d.base.rom_identity()!=identity:raise RuntimeError('ROM metadata changed')
        current_case=out/name
        watch=None
        if backend=='metal':
            current_case.mkdir();watch=ShutdownWatch(current_case);watch.start()
        try:
            guest,log,case=d.run_case(current_case,binaries[backend],backend,source,native_capture=True)
        finally:
            if watch is not None:
                watch.finish()
                assert not watch.failed.is_set() and not watch.report.get("sampler_pid"), "Post-RESULT shutdown sample invalidates timing case"
        report['cases'][name]=case
        try:
            data[name]=d.summarize(guest,log,case,current_case)
            case['task_counters']=read_task_counters(guest/'native-replay-task-counters.csv',case['pid'],data[name][0])
            case['thread_cpu']=read_thread_cpu(guest/'native-replay-thread-cpu.csv',case['pid'],data[name][0])
            previous_window=d.WINDOW
            try:
                d.WINDOW=(0,d.FRAMES);case['full_replay_stats']=d.stats(data[name][0])
            finally:d.WINDOW=previous_window
            qos={thread:{'effective':int(e),'requested':int(q),'relative':int(p)} for thread,e,q,p in re.findall(r'HOST_QOS thread=(\w+) effective=(\d+) requested=(\d+) relative=(-?\d+)',log)}
            case['host_qos']=qos
            if backend=='metal':
                assert set(qos)=={'ui','emulation'}
                assert 'HOST_QOS_INHERIT enabled=1' in log
                assert 'HOST_QOS_INHERIT enabled=0' not in log
                assert qos['emulation']['effective']==33
                case['inherit_ui_qos']=True
                case['fuse_color_import_draw']=True;case['defer_private_import_cache_lookup']=True;case['keep_import_for_proven_depth_clear']=True;case['join_color_depth_import']=False;case['native_publish_ledger_enabled']=True;case['published_buffer_reuse_enabled']=active
                assert 'Metal fused original color import into first draw command' in log
                assert 'Metal joined original color and checked depth imports in one command' not in log
                assert re.findall(r'CARA_METAL_DISABLED_QUEUE_SCOPE_TLS elided=(\d+)',log)==['0']
                witnesses=re.findall(r'Metal native Publish ledger batches=(\d+) original_status_calls_saved=(\d+)',log)
                assert len(witnesses)==1
                batches,saved=map(int,witnesses[0]) if witnesses else (0,0)
                case['native_publish_batches']=batches;case['native_publish_status_calls_saved']=saved
                assert 0<batches<=saved<2**64
                assert not re.findall(r'Metal transfer heaps created=',log)
                assert 'Metal transfer allocation census schema=' not in log
                assert 'Metal depth staging lease requests=' not in log
                lease_rows=re.findall(r'Metal published buffer lease requests=(\d+) new_backings=(\d+) reuses=(\d+) exhausted=(\d+) declined=(\d+) poisoned=(\d+) registrations=(\d+) retired=(\d+) allocated_bytes=(\d+) zeroed_bytes=(\d+) overflow=(\w+)',log)
                assert len(lease_rows)==int(active)
                if active:
                    assert lease_rows[0][-1] in ('false','0')
                    names=['requests','new_backings','reuses','exhausted','declined','poisoned','registrations','retired','allocated_bytes','zeroed_bytes']
                    lease=dict(zip(names,map(int,lease_rows[0][:-1])))
                    assert 0<lease['new_backings']<=16 and lease['reuses']>0
                    assert 0<lease['allocated_bytes']<=32*1024*1024
                    assert lease['requests']==lease['new_backings']+lease['reuses']+lease['exhausted']+lease['declined']
                    assert lease['poisoned']==0 and 0<lease['retired']<=lease['registrations']
                    assert lease['registrations']>=lease['new_backings']+lease['reuses']
                    assert all(0<=value<2**64 for value in lease.values())
                    acquired=lease['new_backings']+lease['reuses']
                    assert acquired<=lease['zeroed_bytes']<=acquired*2*1024*1024
                    case['published_buffer_reuse']={**lease,'overflow':False,'activation_scope':'Wholeprocess real buffer reuse; no ROI-local reuse or per-call causal savings proof. Own backing excludes proof graphs/process RSS.'}
                assert 'Metal WAW padding batching policy=1' not in log
                assert 'CARA_METAL_RETIRED_PREFIX_REUSED active=1' not in log
                assert not re.findall(r'Metal RAW copy observer schema=',log)
                assert 'Metal untracked upload resource verified' not in log
                assert 'Metal reused immutable vertex image after full live-RAM comparison' not in log
                assert 'HOST_LATENCY_ACTIVITY enabled=1' in log and 'HOST_LATENCY_ACTIVITY ended=1' in log
                assert not (guest/'native-pacing-only.csv').exists()
                case['publication_coverage']=True
                case['encoder_worker']=False
                case['vertex_buffer_binding_reuse']=False
                assert 'CARA_METAL_ENCODER_WORKER active=1' not in log
                assert not re.findall(r'CARA_METAL_ENCODER_WORKER_SUMMARY (.*)',log)
                assert 'Metal reused encoder-local vertex buffer binding' not in log
                case['replace_bound_reuse']=False
                assert 'Metal gathered checked resolved rows with original word-copy kernel' in log
                assert ('Metal gathered checked rows using shared copy pipeline' in log)==shared
                q=re.search(r'Native Metal submission window=(\d+) adaptive=(\w+)',log)
                assert q and q[1]=='8' and q[2] in ('true','1')
                assert not re.findall(r'CARA_REGULAR_STAGING runs=',log)
            if backend=='gl':
                assert set(qos)=={'gl'} and qos['gl']['effective']==33
            # Same-renderer frozen selected outputs plus full state/work/file checks.
            ref=ready['references'][backend];folder=Path(ref['folder']);old=d.read(Path(ref['case_file']))
            for key in ref.get('case_key',[]):old=old[key]
            oldguest=folder/'guest';raw=(d.read_ledger(oldguest,backend),
                {f:d.pixels((d.rgb_metal if backend=='metal' else d.rgb_gl)(oldguest,f)[0]) for f in d.CAPTURES})
            c=d.compare(raw,data[name],old,case);report['comparisons'][name+'_vs_retained']=c
            if not c['exact_both_lcds_and_work']:raise RuntimeError('Selected output/state/work/file regression')
            if name!='gl-first':
                c=d.compare(data['gl-first'],data[name],report['cases']['gl-first'],case)
                report['comparisons'][name+'_vs_gl']=c
                if c['state_mismatch_refreshes'] or not c['guest_sdmc_match']:
                    raise RuntimeError('Renderer guest state/work/file mismatch')
            if name in ('metal-on-2','metal-off-2'):
                first=name[:-1]+'1'
                c=d.compare(data[first],data[name],report['cases'][first],case)
                assert c['exact_both_lcds_and_work'];report['comparisons'][name+'_repeat']=c
            if name=='gl-final':assert report['comparisons'][name+'_vs_gl']['exact_both_lcds_and_work']
        except BaseException as e:case.update(passed=False,error=repr(e));raise
        finally:d.write(current_case/'CASE.json',case);d.write(out/'RESULT.json',report)
        print(name,json.dumps({'process_cpu_ms':case['stats']['process_cpu_ms_per_refresh'],'owner_cpu_ms':case['stats']['owner_cpu_ms_per_refresh'],'instructions_per_refresh':case['task_counters']['roi']['instructions_per_refresh'],'cycles_per_instruction':case['task_counters']['roi']['cycles_per_instruction'],'p_cpu_fraction':case['task_counters']['roi']['p_cpu_fraction']}),flush=True)
    metrics={}
    for metric in ['mean','p99','max','worst_rolling_120','owner_cpu_ms_per_refresh','process_cpu_ms_per_refresh']:
        values={kind:[report['cases'][n]['stats'][metric] for n in cases] for kind,cases in
            {'gl':['gl-first','gl-final'],'off':['metal-off-1','metal-off-2'],'on':['metal-on-1','metal-on-2']}.items()}
        drift=max(abs(values['off'][1]-values['off'][0]),abs(values['on'][1]-values['on'][0]))
        margin=min(values['off'])-max(values['on'])
        gl_drift=abs(values['gl'][1]-values['gl'][0]);vs_gl=min(values['gl'])-max(values['on'])
        metrics[metric]={**values,'max_metal_repeat_drift':drift,'on_off_margin':margin,
            'on_below_both_off_beyond_drift':margin>drift,'gl_drift':gl_drift,
            'on_vs_gl_margin':vs_gl,'on_below_both_gl_beyond_drift':vs_gl>max(gl_drift,abs(values['on'][1]-values['on'][0]))}
    for label,extract in [('kernel_cpu_ms',lambda c:c['task_counters']['roi']['system_cpu_ms_per_refresh']),('instructions_per_refresh',lambda c:c['task_counters']['roi']['instructions_per_refresh']),('nonowner_all_lifetimes_residual_ms',lambda c:c['stats']['process_cpu_ms_per_refresh']-c['stats']['owner_cpu_ms_per_refresh']),('nonowner_paired_live_only_ms',lambda c:sum(t['cpu_ms_per_refresh'] for t in c['thread_cpu']['roi']['threads'] if not t['owner']))]:
        values={k:[extract(report['cases'][n]) for n in names] for k,names in {'gl':['gl-first','gl-final'],'off':['metal-off-1','metal-off-2'],'on':['metal-on-1','metal-on-2']}.items()}
        drift=max(abs(values['off'][1]-values['off'][0]),abs(values['on'][1]-values['on'][0]));margin=min(values['off'])-max(values['on'])
        metrics[label]={**values,'max_metal_repeat_drift':drift,'on_off_margin':margin,'on_below_both_off_beyond_drift':margin>drift}
    # Per-PID cumulative CPU deltas over the observed late-scene window.
    daemon_windows={}
    for name,case in report['cases'].items():
        samples=[v for v in background if v.get('case_name')==name and v['phase']=='scored']
        total=0.0;interval=0.0;pid_changes=0
        for a,b in zip(samples,samples[1:]):
            before={x['pid']:x for x in a['services']};after={x['pid']:x for x in b['services']}
            interval+=b['monotonic_s']-a['monotonic_s']
            pid_changes+=len(set(before)^set(after))
            total+=sum(max(0,after[p]['cpu_seconds']-before[p]['cpu_seconds']) for p in set(before)&set(after))
        daemon_windows[name]={'observed_cpu_seconds':total,'observed_wall_seconds':interval,
            'mean_observed_core_equivalents':total/interval if interval>0 else None,
            'sample_count':len(samples),'pid_changes_between_samples':pid_changes,
            'scope':'Capture2400 through clean exit, not exact400-refresh ROI; CPU for process lifetimes outside consecutive observations is unsampled.'}
    report['original_user_data_after']=original_user_data.verify(ready,normal_quiet)
    report.update(passed=True,metrics=metrics,daemon_windows=daemon_windows,rom_final_sha256=d.sha(d.base.ROM))
    assert report['rom_final_sha256']==ready['rom']['sha256']
except BaseException as e:report.update(passed=False,error=repr(e));raise
finally:report['background_checks']=background;d.write(out/'RESULT.json',report)
