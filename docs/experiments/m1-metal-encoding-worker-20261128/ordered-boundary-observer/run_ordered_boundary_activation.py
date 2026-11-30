import sys,json,re,time,signal,threading,subprocess,os
from pathlib import Path
sys.dont_write_bytecode=True
sys.path.insert(0,'/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-m1-jit-metal-current-20261125')
import replay_dual as d
root=Path(__file__).resolve().parent;source=Path('/Volumes/Fast/CaraBuild/cara-m1-jit-metal-current-20261125')
ready_path=root/'ORDERED-BOUNDARY-ACTIVATION-READY.json';ready=d.read(ready_path)
assert d.sha(Path(__file__))==ready['runner_sha256']
for p,h in ready['harness_hashes'].items():assert d.sha(Path(p))==h
for p,h in ready['source_hashes'].items():assert d.sha(source/p)==h
for p,h in ready['gate_hashes'].items():assert d.sha(root/p)==h and d.read(root/p)['passed']
d.base.ROM=Path(ready['rom']['path']);d.base.quiet();revision,binaries,audits=d.signin(source/'work/m1-jit-dual',source)
assert revision==ready['revision'] and d.sha(d.base.ROM)==ready['rom']['sha256'] and list(d.base.rom_identity())==ready['rom']['identity']
for k,p in binaries.items():assert d.sha(p)==ready['binaries'][k]['sha256']
release=root/'ORDERED-BOUNDARY-ACTIVATION-RELEASE.json';assert not release.exists()
with release.open('x') as stream:json.dump({'released':True,'source_ready_sha256':d.sha(ready_path),'one_native_only':True},stream,indent=2)
out=root/'ordered-boundary-native-1';out.mkdir();report={'passed':False,'source_revision':revision,'scope':ready['scope'],'source_ready_sha256':d.sha(ready_path)}
original=d.host_flags
preset=ready['metal_env']
def flags(*a,**kw):
 env=original(*a,**kw);env.update(preset)
 env.update(CARA_NATIVE_REPLAY_TASK_COUNTERS='1',CARA_NATIVE_REPLAY_THREAD_CPU='1',CARA_NATIVE_METAL_INHERIT_UI_QOS='1',CARA_METAL_TRACE_RAW_COPY_ELIGIBILITY='0',CARA_METAL_BATCH_WAW_PADDING='0',CARA_METAL_NATIVE_PUBLISH_LEDGER='1',CARA_METAL_NATIVE_SEGMENTS_LEDGER='0',CARA_METAL_TRANSFER_HEAPS='0',CARA_METAL_TRANSFER_ALLOCATION_CENSUS='0',CARA_METAL_TRACE_SUBMISSION_BOUNDARIES='0',CARA_NATIVE_REPLAY_BOUNDARY_SIGNPOSTS='0',CARA_METAL_REUSE_RETIRED_PREFIX='0',CARA_METAL_LEGACY_DISABLED_QUEUE_SCOPE='1',CARA_METAL_JOIN_COLOR_DEPTH_IMPORT='0',CARA_METAL_DEDUP_DRAW_PUBLICATIONS='0',CARA_METAL_RETAIN_VERTEX_IMAGES='0',CARA_METAL_VERIFY_RETAINED_VERTEX_IMAGES='0',CARA_METAL_UNTRACKED_UPLOAD_SOURCES='0',CARA_METAL_ENCODER_WORKER='0',CARA_METAL_ENCODER_BATCHED='0',CARA_METAL_ENCODER_PREPARE_INPUTS='0',CARA_METAL_ENCODER_RETIRED_FENCE='0',CARA_METAL_REUSE_VERTEX_BUFFER_BINDINGS='0',CARA_NATIVE_PACING_OBSERVATION='0',CARA_METAL_REUSE_REJECTED_VERTEX_PROBES='1')
 for k in ['INDEX_SNAPSHOT_PROOF','VERIFY_INDEX_SNAPSHOT_PROOF','REUSE_RAW_RESOLVE_PROOF','VERTEX_CACHE_ORDERED_EVICTION','REUSE_SAMPLER_BINDINGS','REUSE_SCAN_STATUS','CACHE_COMPLETED_WRITERS']:env['CARA_METAL_'+k]='0'
 env.update(CARA_METAL_ORDERED_BOUNDARY_OBSERVER='1',CARA_METAL_ORDERED_BOUNDARY_PATH=str(a[2]/'ordered-boundary.bin'),CARA_METAL_ORDERED_BOUNDARY_SOURCE_SHA256=ready['observer_source_sha256'],CARA_METAL_ORDERED_BOUNDARY_REPLAY_SHA256=d.sha(ready_path))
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
def read_after_exit(native, case):
    assert case['exit']==0 and case['group_empty'] and not case['cleanup']
    assert not d.base.group_alive(case['pid'])
    reader=root/'read_ordered_boundary.py'
    parser=Path(ready['parser']['path'])
    assert d.sha(reader)==ready['reader_sha256']
    assert d.sha(parser)==ready['parser']['sha256']
    result=native/'ORDERED-BOUNDARY-READ.json'
    args=[sys.executable,str(reader),'--parser',str(parser),
          '--parser-sha256',ready['parser']['sha256'],
          '--trace',str(native/'guest'/'ordered-boundary.bin'),
          '--pid',str(case['pid']),'--source-sha256',ready['observer_source_sha256'],
          '--replay-sha256',d.sha(ready_path),'--output',str(result)]
    receipt={'passed':False,'cleanup':[],'timeout_seconds':10,'log_limit_bytes':2**20}
    child=None;start=time.monotonic();logpath=native/'ordered-reader.log'
    try:
        d.base.quiet()
        with logpath.open('xb') as stream:
            child=subprocess.Popen(args,stdout=stream,stderr=subprocess.STDOUT,start_new_session=True)
            receipt['pid']=child.pid
            while child.poll() is None:
                d.base.quiet(child.pid)
                if time.monotonic()-start>10:raise TimeoutError('Post-exit reader exceeded10s')
                if logpath.stat().st_size>2**20:raise RuntimeError('Post-exit reader log exceeded1MiB')
                time.sleep(.1)
        assert logpath.stat().st_size<=2**20
        assert child.returncode==0 and not d.base.group_alive(child.pid)
        parsed=d.read(result)
        assert parsed['passed'] and parsed['merge_authority'] is False
        d.base.quiet()
        receipt['passed']=True
        return parsed
    except BaseException as error:
        receipt['error']=repr(error);raise
    finally:
        if child is not None:
            for sig in (signal.SIGTERM,signal.SIGKILL):
                if not d.base.group_alive(child.pid):break
                try:os.killpg(child.pid,sig);receipt['cleanup'].append(sig.name)
                except ProcessLookupError:pass
                try:child.wait(timeout=3)
                except subprocess.TimeoutExpired:pass
            child.wait(timeout=4)
            receipt.update(exit=child.returncode,group_empty=not d.base.group_alive(child.pid))
        receipt['elapsed_seconds']=time.monotonic()-start
        d.write(native/'ORDERED-READER-PROCESS.json',receipt)
for sig in (signal.SIGTERM,signal.SIGHUP):signal.signal(sig,d.warm.interrupted)
watcher=None
try:
 native=out/'native';native.mkdir();watcher=ShutdownWatch(native);watcher.start()
 try:guest,log,case=d.run_case(native,binaries['metal'],'metal',source,native_capture=True)
 finally:
  watcher.finish();assert not watcher.failed.is_set() and not watcher.report.get('sampler_pid'),'Shutdown sample invalidates native diagnostic closure'
 report['case']=case;data=d.summarize(guest,log,case,native)
 assert 'CARA_METAL_RETIRED_PREFIX_REUSED active=1' not in log
 for tag,ref in ready['metal_references'].items():
  folder=Path(ref['folder']);old=d.read(Path(ref['case_file']))
  for key in ref.get('case_key',[]):old=old[key]
  raw=(d.read_ledger(folder/'guest','metal'),{f:d.pixels(d.rgb_metal(folder/'guest',f)[0]) for f in d.CAPTURES})
  comp=d.compare(raw,data,old,case);report.setdefault('comparisons',{})[tag]=comp
  assert comp['exact_both_lcds_and_work']
 assert 'export_failed=1' not in log
 assert not re.findall(r'Metal RAW copy observer schema=',log)
 assert 'Metal WAW padding batching policy=1' not in log
 report['ordered_boundary']=read_after_exit(native,case)
 report['passed']=True
except BaseException as e:report['error']=repr(e);raise
finally:
 d.write(out/'RESULT.json',report)
print(json.dumps({'passed':report['passed'],'scope':'One metadata-only ordered trace, not a performance comparison'}),flush=True)
