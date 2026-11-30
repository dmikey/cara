# M1 Metal: owned vertex snapshots and asynchronous encoding

**Later source review found a worker-only data race in the versions below:** the input texture ordinal cache read non-atomic VideoCore::g_current_frame from the encoding worker. Passing pixel/work checks did not prove thread safety. Do not enable or promote those archived revisions. The corrected source captures the producer frame in each owned packet and rejects worker calls missing that context; fresh runtime verification is separate. Installed/public apps never enabled this experiment. See FRAME-IDENTITY-FIX.md.

Private source 14771018ff807ae057b14c4074be1c06a3b56fb8, based on e3b9ca2. Public and installed apps remain unchanged. The experiment keeps both checked row gathers, pacing activity and call-local publication coverage ON; page filters, map-bound reuse and UI QoS inheritance remain OFF. JIT, guest CLK100, cap100, 1x, all four timers, SDL sound, full GPU reference/actual vertex and quaternion work, frame skipping OFF.

## Ownership boundary

`CARA_METAL_ENCODER_WORKER=1` enables a private scale-1 worker. It uses the unchanged Common::HostRenderQueue: FIFO, maximum128 live jobs and32MiB declared CPU input payload, including executing jobs. Native bindings acquire a strongly owned immutable BindingStorage snapshot; a64-slot pool reuses only snapshots with no consumer. Idle retention is byte-bounded, and busy snapshots remain pinned. Fresh guest RAM reads and complete input-byte validation stay intact; there is no address-only RAM version inference or extra payload copy.

The producer retains authority maps, pending attachment metadata, invalidations, notices and publication. The worker owns the upload arena, encoder and commit. Commit runs after queued draws and drains before authority publication. Deferred depth-clear acknowledgement and borrowed inputs use synchronous worker calls. Scale2 uses the original path. Errors poison the queue, reject publication and reach the caller; cleanup joins and releases worker-local GPU caches in an autorelease pool. No user app or service is signalled.

Existing `CARA_METAL_REUSE_REJECTED_VERTEX_PROBES=1` is identical in both serial and worker controls. It avoids comparing a known-failed exact cache entry twice within one immutable lookup, retaining all first comparisons, shape checks, fresh guest bytes and full equality checks. Its previous neutral whole-workload result is not presented as a new win.

## Evidence and limits

The new integration component passed delayed immutable-snapshot reads, pinning/reuse/idle-budget/oversize cases, FIFO publication, synchronous clear ownership, executing-byte backpressure, first-error propagation, cancellation and worker cleanup. It compiles the actual pool and existing queue. It does not prove GPU rendering or performance. Closed historical fixtures were not repeated.

The first engine build caught a new local bool named `committed` colliding with the original ticket variable. The failed source/log/receipt remain preserved; the reviewed fix renamed only the bool and its guard to `submit_ok`. The second Metal and GL builds/audits passed. A manifest-preparation Path variable was also shadowed before any native release; the failure and correction remain preserved. No failed gameplay run was retried.

Detailed owner-thread CPU-category and frame-cost modes are explicitly rejected with the worker: their TLS counters would miss worker work. The comparison uses common owner and whole-process CPU clocks plus whole-worker lifetime CPU and queue totals. Worker CPU overlaps process CPU and must not be added to it. Queue blocked admissions are counts, not wait durations; frame tails and process CPU remain the acceptance criteria. Relocating encoding alone is not a CPU saving.

One reviewed GL/serial/worker/worker/serial/GL sequence runs normal boot3000 refreshes with the original A-input schedule, scores2401..2800 and checks captures800/1600/2400/3000. Every next case requires full prior PASS; no automatic retries. Same-renderer both LCDs, guest state/ticks/core PCs, work vectors and files must match retained references. Cross-renderer upper-screen numerical differences remain explicit; lower-screen exactness is reported independently. Background daemon activity is allowed by the user and observed, while installed-app/helper/gameplay-lock/compiler/owned-cleanup gates stay active.

Local evidence root: `/Volumes/Fast/CaraBuild/cara-m1-metal-results-20261127.noindex`. Exact plan: `ENCODE-WORKER-SOURCE-READY.json`; runner: `run_reviewed_encode_worker.py`; output: `encode-worker-renderer-matched-1/RESULT.json`. No ROM, save, private input or screenshot payloads are published in this document.

## Counter-free result: reject this worker granularity

All six full native correctness/cleanup gates passed. Each scored window contains278153 draw requests,4782 command lists,4782 display transfers,3985 texture copies,6376 fills, zero software-vertex draws and zero skipped draws. Both worker runs match the retained serial renderer exactly at all four selected both-screen captures, and all selected guest state/ticks/work/files match. All native processes exited0, reaped, group empty, cleanup[]. Pacing activity started and ended normally.

| ms/refresh | GL first | Metal serial1 | Metal worker1 | Metal worker2 | Metal serial2 | GL final |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |

| Mean | 16.68063 | 16.66467 | 16.66526 | 16.60609 | 16.66540 | 16.60761 |
| p99 | 21.63046 | 17.62083 | 16.96858 | 16.90929 | 17.03146 | 17.67288 |
| Worst | 48.50308 | 20.45137 | 20.49625 | 20.40896 | 20.50858 | 18.01079 |
| Worst rolling120 | 17.10991 | 16.69988 | 16.69805 | 16.69792 | 16.69962 | 16.67583 |
| Owner CPU | 9.19010 | 13.67882 | 12.95713 | 13.13787 | 13.66788 | 8.96330 |
| Process CPU | 16.77679 | 17.87500 | 20.37712 | 20.79509 | 17.91277 | 15.98595 |

The worker lowers owner CPU by0.5300..0.7217ms relative to the serial controls, but raises process CPU by at least2.46436ms (about13.76%). Serial process CPU drift is only0.03777ms; worker repeat drift0.41797ms. This is a reproducible total CPU regression, not a gain hidden by control noise. Its roughly unchanged16.7ms capped wall mean and lower one-run p99 do not offset the extra CPU or establish a stable frame-tail win. Keep worker OFF; existing private pacing/row/coverage preset stays unchanged.

Both workers encoded1536614 draws:1521922 asynchronous and14692 synchronous. Each processed1614646 queue jobs, all completed, errors0/cancelled0/live0/blocked0, high-water66jobs and at most33541632 declared bytes (below33554432 budget). Worker lifetime CPU7.502/7.676s includes startup/teardown and is NOT the400-refresh score. No queue admission block occurred; this does not measure commit-RPC wait time or prove absent GPU waits. The worker must be made cheaper before considering overlap as a win. Per-draw host-job dispatch and snapshot lifetime/locality are concrete follow-up suspects, not yet proven exclusive causes.

Cross-renderer output: bottom panel exact at1600/2400/3000; at800 nine channels differ (RGB MAE0.00015625,max4). Upper MAE0.097743/0.117354/0.121997/0.303108 at800/1600/2400/3000. These match the frozen same-renderer references; no new worker pixel change. Visual inspection of both terminal composites confirms the same Gadd laboratory scene and lower-panel background. Do not claim exact cross-renderer upper parity or whole-library validation.

A separate worker stack sample follows; it is excluded from the timing table.

## Separate CPU stack: the worker is not saturated

One2-second/1ms-requested sample after capture2400 passed the full native replay and all selected both-screen/state/work/file checks. Native and separately owned sampler exited0/reaped/group-empty. No timing claim uses this instrumented replay. The collected stack contains714 observations for the encoding thread;572 are under its condition-variable idle wait. Its draw jobs still contain full ImmutableVertexTexture comparisons and UploadDraw. On the producer, CaptureMetalRawIndices/current guest reads, texture decode, authority publication, per-draw Enqueue/condition-variable notifications and synchronous clear/Commit waits remain visible. These are sampled locations, not exclusive CPU durations or proof of memory stalls.

The queue is frequently empty in this observation and recorded zero capacity blocks in both timed runs. Increasing queue capacity is therefore not an evidence-backed fix. The current worker only transfers encoding; it does not transfer vertex capture, sampled-texture preparation or authority bookkeeping. A future revision should amortize host dispatch over existing compatible draw groups and prove any earlier preparation is immutable, without delaying required commits/publications or hiding their cost. Compare process CPU and frame tails again; never accept only lower owner CPU. Do not claim the sample attributes the entire2.46ms regression to notification calls.

The duplicate-failed-probe flag was set identically in all four Metal timing controls, but its one-time activation message did not occur in those logs. No measured repeat-probe saving is claimed for this scene. Large hit-side equality checks still require fresh bytes absent a complete RAM-write ownership/version contract. Do not skip them based only on addresses, missed invalidations or high cache hit rate.

Worker source and results are preserved on the private archive/review branches. No public default, installed app, GPU kernel, guest setting, mobile device, service or volume was changed. All owned runtime/compiler/sampler jobs closed. Runtime performance acceptance: FAIL; selected correctness acceptance: PASS; worker remains defaultOFF.

## Later measured work and Apple-specific review

See [accounting and prepared packets](ACCOUNTING-AND-PREPARATION.md), [retained vertex CPU images and the GLES gap](APPLE-VERTEX-IMAGE-REUSE.md), and [the pinned Neroli source review](NEROLI-REVIEW.md). These distinguish selected correctness, total process CPU, retired instructions, host scheduling and cold shader costs. No worker, binding-reuse or publication-dedup default is promoted by those investigations.


## Exact submission boundary follow-up

See [Metal/OpenGL timing accounting](DRIVER-TIMING-ACCOUNTING.md) for the actual sampler-free thread breakdown, failed System Trace preservation, and the caller attribution that separates color/depth attachment imports from texture decoding. The proven-depth-clear initialization fusion passed selected correctness and exact submission-count closure, then reduced measured total process CPU by 0.37037 ms per refresh (2.08%) beyond repeat drift. It remains enabled only in the private preset. Real-depth import joining and disabled-diagnostic TLS elision did not pass the required total-CPU timing gate and remain off in that preset. Running-thread CPU profiles identify ownership validation and submission as the next leads; their sample weights are not recoverable milliseconds. Public defaults remain unchanged. [Native diagnostic summary](private-import-depth-activation-1--SUMMARY.json) and [caller trace summary](submission-boundary-trace-1--SUMMARY.json).


## Safe native publication validation

[NATIVE-PUBLISH-LEDGER.md](NATIVE-PUBLISH-LEDGER.md) records the private dependency/error proof, actual correctness gates and one completed six-case M1 comparison: total CPU fell0.78666ms/refresh (4.40%) beyond repeat drift, with no material tail regression. Metal still uses more CPU than OpenGL in this scene. Mali specialization controls separately passed selected correctness but increased shader costs and remain OFF.

[Fresh post-ledger CPU profiles](POST-LEDGER-CPU-PROFILE.md) identify submission, transfer allocation and repeated read-side validation as the next leads. Their CPU weights are attribution, not a new quiet gain.

[Transfer allocation counts](TRANSFER-ALLOCATION-CENSUS.md) and the [physical heap component](transfer-heap-component/README.md) narrow the resource-creation lead. The component passed; the engine still rejects heap inputs pending a scoped compatibility proof. No new heap performance result is claimed.

[Scoped transfer heaps](SCOPED-TRANSFER-HEAPS.md) now passed real Luigi correctness and allocation closure. Performance is gated on the one frozen comparison after the Mali host window. Public defaults stay unchanged.

## Current ordered submission evidence

The [current ordered-boundary diagnostic](ordered-boundary-observer/README.md) passed the full selected M1 lab replay gates and traced 194 submissions across five VideoCore frames. Repeated queue polling is now visible, but the proposed initial/final check hoist is unsafe while commands are pending. No CPU gain or new batching policy is claimed. The first header compile failure, reviewed include repair, actual CPU/build/native gates and retained counterexample are preserved.

## Reconciling the M1 owner and process CPU savings

The [retained counter and worker-stack analysis](cpu-savings-attribution/REPORT.md) shows most of the descriptive mean saving survives: owner CPU falls0.231ms/ref and process CPU falls0.199ms/ref. Only0.031ms is offset elsewhere; promotion still fails the original repeat-drift rule. The supplementary accounting includes exited threads, unlike the paired-live nonowner subtotal. In the retained OFF controls Metal has1.855ms/ref more kernel CPU than OpenGL, offset by0.836ms less user CPU. Earlier running stacks identify IOGPU submission workers, without exposing kernel internals or establishing per-API durations. No native/profiler experiment or default change was made for this analysis.

## Resolved kernel resource attribution

The [new kernel-stack profile and retained caller attribution](kernel-resource-attribution/REPORT.md) separate allocation on the emulation thread from driver residency/submission work. AllocateBytes is the nearest native caller in83 of134 owner kernel-bearing samples;536 nonowner kernel-bearing samples contain the driver submit stack. These are sample incidences, not API durations or a new gain. Selected Metal correctness passed; the conditional OpenGL control stopped on a busy installed-app gameplay lock and is excluded without retry. Persistent transfer-buffer leases and bounded explicit residency are source investigations only; no new optimization or default is enabled.
