# M1: where the OpenGL / native Metal timing gap goes

## Controlled thread accounting

Physical M1, private source8399186, same normal-boot Dark Moon replay into Gadd's laboratory. JIT, CLK100%, all guest cores/timers, SDL sound, 1x, frame skip off, pacing on. Normal OpenGL render worker remains on; native Metal encoding worker remains off after its closed negative total-CPU experiments. Both renderers use fixed foreground33 for their emulation threads. Three own-task and thread CPU snapshots only (origin0,2400,2800); no stack sampler, per-draw clocks or fine category clocks in this four-case bracket. Never confuse summed CPU time across parallel threads with elapsed refresh time.

| Case | Process CPU ms/ref | Emulation owner CPU | GL render worker CPU | Other CPU, excluding GL worker | Kernel CPU total | Instructions/ref |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| gl-first | 16.532 | 9.295 | 6.404 | 0.833 | 1.894 | 113,197,920 |
| metal-first | 20.474 | 15.297 | — | 5.178 | 4.737 | 136,328,993 |
| metal-last | 21.979 | 16.237 | — | 5.742 | 5.253 | 136,092,015 |
| gl-final | 16.364 | 9.130 | 6.409 | 0.825 | 1.853 | 113,098,292 |

All four cases passed exact selected same-renderer both-LCD/state/work/file checks, repeated outputs and guest-work comparison across renderers; every owned native group exited cleanly. Cross-renderer upper-panel precision differences remain separately documented; this is not a claim of exact cross-renderer pixels or all RAM/VRAM. There were no new/gone/unavailable threads in the scored snapshots. Paired-thread sums reconcile to the process clock within about0.000153ms/ref (signed non-atomic/rounding residual retained). Individual thread snapshots are not simultaneous.

The important decomposition is to include OpenGL's render worker: GL owner+dominant worker cost about15.54–15.70ms CPU/ref; native Metal owner cost15.30–16.24ms. The remaining process gap largely lies in Metal's other threads (5.18–5.74ms/ref versus GL's roughly0.83ms after excluding its render worker). The GL dominant worker role is identified in a separate same-work stack profile; per-process thread IDs differ. This is evidence to inspect native Metal runtime submission/dispatch/kernel activity, not evidence that every unnamed workqueue thread has been uniquely assigned to a private driver function. Metal still retires about20% more process instructions than the GL controls. The complete raw counters and P-core residency remain in the adjacent JSON.

## What Apple's GL compatibility renderer actually exposes

In the separate stack profile, ordinary GL draws enter `AppleMetalOpenGLRenderer`, including `GLDContextRec::setRenderState`, `setRenderSamplersAndTextures`, `setTexturesAndSamplersInternal`, `prepareResourceForGPUAccess` and `GLRResourceList::addResource`. Its render worker runs through Cara's HostRenderQueue, GLEngine and Apple's renderer. This demonstrates that this Mac's OpenGL path is reaching Metal through Apple's compatibility implementation; it is not a general assertion about every OS/device driver.

The native Metal stack exposes `com.Metal.CommandQueueDispatch`, `_MTLCommandQueue::_submitAvailableCommandBuffers`, `IOGPUMetalCommandQueue::_submitCommandBuffers`, `IOGPUCommandQueueSubmitCommandBuffers` and kernel traps. This directs the next GPU trace toward command-buffer boundaries, batching and submission/wakeup activity. It does not prove which particular buffer caused a given kernel CPU interval. Apple's private source, exact internal queue policy, compiler decisions and full resource contents are not available from these samples.

Raw4-second stack counts are wall-stack observations, not exclusive CPU durations or GPU utilization. Dispatch queues can aggregate multiple threads in sample output. The CPU accounting above is from a separate sampler-free bracket precisely because sampling perturbs timing. No source/worker-policy gain is claimed from a lower emulation-owner CPU alone.

## Profiler cost and next evidence

The dense40category CPU diagnostic passed selected correctness but executed6,226,381 timed scopes over400refreshes, about15,566/ref. It retired171.77M instructions/ref versus134.15M in the separately sampled Metal case. The observer is material; those fine category timings must not be presented as quiet renderer cost. A default-compatible cadence17 helper was CPU-checked and built: it samples diagnostic clocks on24of400refreshes, both parities, while executing every guest/GPU operation. It has not yet been used for a native category result. Sparse frame sampling reduces global perturbation but does not eliminate per-scope clock bias on the sampled frames.

Xcode Metal System Trace and Points of Interest are available. A subsequent private buildd420056 adds three opt-in public-frame signposts at0/2400/2800 so driver GPU submissions can be aligned with the exact scored interval. The one bounded GL capture failed during trace saving after the native replay completed successfully. The polling limit was soft: a large save chunk exceeded the 512 MiB logical limit (about796 MB final logical size, about5.22 GB allocated). The owned recorder was cleaned up. The incomplete trace could not export a table of contents (missing template); one bounded offline raw import also failed with an Apple continuation leak and timed out. No Metal trace was recorded and no capture was retried. Neither trace supplies a GL command-buffer count or exclusive GPU stage timings. Traces are private and are not pushed to GitHub. No quiet performance claim comes from a system trace.

## Preservation

All original failed/positive source, reader and build receipts remain under `/Volumes/Fast/CaraBuild/cara-m1-metal-results-20261127.noindex/`. The new actual-thread clock gate passed; the first synthetic reader gate failed because its fixture incorrectly treated a missing final helper row as malformed, although that is a valid exited-thread case. The fixture-only correction and failed version are retained; reader/production observer algorithms did not change for that fix. Existing closed component/task-counter fixtures were not repeated. Public apps, defaults and mobile devices remain untouched. Untracked uploads, retained vertex CPU images, encoding worker, binding reuse and publication dedup remain off.


## Submission boundary evidence and closed fusion test

Retained primary-queue accounting reports 48.82 tracked command buffers per refresh in submit refreshes2400–2799:15.94Draw,9.9625Copy,9.9625Sample,11.955Display,1Present. It is a separate instrumented replay with publication metadata dedup enabled; it does not establish counts for the sampler-free bracket or the GL driver. Whole replay coverage lacks two GPU endpoint records. The Sample producer includes base texture decoding and mip assembly; only136 mip assemblies occurred in the whole replay, against1,300,817 mip-cache hits. The new caller trace below identifies these late Sample submissions as attachment imports, not base texture decodes. Ten Sample commands/ref must not be described as ten mip rebuilds/ref. GPU endpoint durations overlap and must not be added to CPU or elapsed frame time.

The exact pending-copy/decode fusion experiment e00cfe2 is CLOSED with zero activation. CPU mapping/component and engine build gates passed. One diagnostic OFF→ON pair completed natively with selected same-renderer LCDs/state/work/files matching the frozen control; the ON case then failed its required activation assertion. Both candidate and hit counters were zero. No timing bracket was released or run. This is not a speed result. Zero candidates alone does NOT prove an earlier flush: its counter is after residency, VRAM, size, format, worker and callback eligibility checks. The immediate cause remains unassigned.

Source inspection identifies explicit pending-copy publication boundaries in Record, RecordPica, SubmitSampledTextureBuild, DecodeTexture, ReadGuest, InvalidateGuest, attachment acquisition and transfer paths. Material preparation acquires attachments before DecodeTextureMips. ReadGuest and invalidation conservatively publish a pending copy even when an unrelated draw attachment could otherwise stay open. These are source hypotheses, not a runtime histogram of causes. Never remove such a boundary without identifying the exact destination stripes, requested read/write range, authority visibility and producer completion dependency.

The next diagnostic should count pending-copy publications by caller and refresh, and classify decode-entry rejection reasons separately. Use bounded fixed storage, no per-event logs or clock calls, no work cap, an overflow failure marker, and emit only after native exit. Record overlapping destination stripes versus requested access ranges where known. Keep command ordering, resource leases, publication and waits unchanged. This can distinguish mandatory guest visibility from conservative unrelated boundaries before testing a batching change. No source observer or runtime release for that next diagnostic has been staged yet.

## What is established versus still unknown

Established: normal GL keeps a6.4ms/ref render worker; combining it with the owner makes those two threads close to native Metal's owner. Native Metal's remaining runtime threads and kernel CPU account for most of the process gap. Exact own-task interrupt wakeups are LOWER for Metal(.88/.965 perref) than GL(2.1825/1.865), with package-idle wakeups0 in all four cases. Therefore “more hardware interrupts” is not supported by this bracket. Higher submission/dispatch CPU is plausible from the independent stacks but is not uniquely attributed per buffer.

Unknown: Apple's private command aggregation, exact resource-patching/hazard tracking cost, allocation/residency policy, CPU time per submission and exclusive GPU vertex/tiler costs. Stack names identify operations, not their exclusive CPU cost. We cannot claim to enumerate everything in closed driver code. We can account for externally observable CPU, instructions, work, ordering and completion, then test equivalent policies individually.

Compensation order: establish actual publication causes first; combine only independent copy/decode/transfer work while preserving authority and resource lifetime; require fewer total process/kernel CPU milliseconds and unchanged full guest work, both selected screens and tail frames. Owner-thread relief, fewer calls or fewer instructions alone are insufficient. Keep shader cold-start translation measurements separate from this warmed scored window.


## Actual caller trace: framebuffer imports, not texture decodes

One private source cdef497 normal-boot diagnostic PASS/CLOSED, all3000refreshes. Original both selected LCDs/state/ticks/work/files exact against frozen Metal control; native0/reaped/groupempty. Histogram fixed128capacity,23records,overflow0,6,194,983events; no per-event log or timer. This is an instrumented attribution result, not quiet timing.

The2400..2799 caller counts identify ALL3985Sample imports: AcquireTiledColor3188(7.97/ref), AcquireTiledDepthStencil797(1.9925/ref). DecodeTexture and mip-chain submission have ZERO Sample submissions in that window. More than a million decode-entry calls hit existing texture paths. Their rejection masks are no pending copy(656728) and no pending copy plus non-VRAM source(408861). This supersedes the earlier unverified interpretation that the late Sample commands were base texture decodes. Private source bytes and original failed fusion receipts remain unchanged.

Pending copy publication causes: CopyTexture dependent-copy boundary780, Fill779, TransferDisplay779, FlushGuest53; sum2391 equals tracked pending-copy commits. Whole boot17391publications reconcile exactly to the original batch counter. Immediate Copy PublishBytes contributes another1594commands in the scored window. No deferred copy reaches DecodeTexture in this replay.

Pending draw publication causes: Record capacity boundary3188, TransferDisplay2391, Fill797; total6376. Display byte publications4782, Present400. These are observed API/ownership boundaries, not evidence that each can be removed. In particular dependent guest copies and CPU visibility retain their checks.

The next isolated candidate holds the original, fully encoded color initialization command until an immediate first draw adopts it. It keeps the same source bytes, import kernel, private tracked texture and draw kernel; any intervening publication uses the original standalone import. Pure CPU vertex reads do not consume a private color initialization texture or create guest authority. This is defaultOFF and not a performance claim; source/build and actual OFF/ON correctness/positive-activation/command closure gates must precede timing. Depth imports remain unchanged.


### Color seed alone closed; exact raw-cache boundary isolated next

Source5425b81 actual OFF/ON diagnostics completed all3000refreshes with selected bothLCD/state/work/files exact, but first-draw adoption0 and required activation failed. CLOSED; no timing release for that attempt. Original source-generator enum-name assertion failed before writing/applying production source; preserved v1failed generator, source2 corrected before sole build.

Source inspection then found DecodeTexture's raw-RAM byte cache calls PublishPending before complete byte equality lookup unless a recorded unrelated draw is pending. A private color initialization is not a recorded draw, so that conservative call submits it even on a cache hit that issues no GPU work. New isolated source0ce82db adds defaultOFF CARA_METAL_DEFER_PRIVATE_IMPORT_CACHE_LOOKUP. Both diagnostic arms hold color initialization seed1; only raw-cache publication boundary toggles0vs1. This does not broaden cache admission: the complete empty-native-authority check, exact key, full source bytes and full memcmp remain. Hits reuse the same immutable texture. Misses still publish before original ResolveBytes/decoder/newcommand. A private fresh color import writes no guest bytes/authority; its command/source/target remain retained and any intervening real visibility path uses the standalone import.

No performance result yet. A new OFF/ON selected-correctness/activation/exact-command-closure gate is in progress. This is a new boundary experiment with prior failed seed-only receipt retained, not a native retry of the same binary/policy.


### Exact depth-clear boundary

The raw-cache-boundary-only diagnostic0ce82db also completed selected bothLCD/state/work/files exact but adoption0, so CLOSED with no timing. The source/counter closure isolates an earlier boundary: whole20379colorimports=14692deferreddepthclears+5687realdepthimports. In the scored interval3188colorimports=2391deferredclears+797realdepthimports. AcquireTiledDepthStencil unconditionally published initialization before checking whether depth work was already a proven deferred clear. Therefore every color initialization was submitted there before reaching the first draw or raw cache lookup.

Source47e6949 new defaultOFF CARA_METAL_KEEP_IMPORT_FOR_PROVEN_DEPTH_CLEAR queries the EXISTING FullDepthFill ownership proof early only with private color initialization/no recorded draw/no pending copybatch/old1x+stencil+clear-fusion eligibility. The proof requires one exact complete NativeSegment, correct queue/rawbuffer/range/length, complete or tracked producer, and matching uniform fill history. This query performs no GPU operation or guest write. A proven clear retains initialization for the original deferred-clear plus original firstdraw; all real imports, missing/uncertain ownership and ordinary paths keep original publication/reserve/import checks. New initialization, raw-cache and depth-clear flags remain defaultOFF.

One fresh ON diagnostic is compared with the already completed native0ce82db control; its failed activation receipt is explicitly not promoted to PASS. This avoids repeating the control. A positive actual fusion, all selected outputs/work and exact total command reduction must pass before a new same-source six-case timing bracket is released. No speed result yet.


### Actual proven depth-clear fusion diagnostic PASS

Source47e6949 one fresh ON replay completed3000refreshes, native0/reaped/groupempty, full1536614native encodeddraws. Full selected state/ticks/work/files and both selectedLCDs exact against frozen control and the retained completed native control. Original14692proven-depth-clear decisions remain;14687color initializations joined first draw, while intervening cold-path dependencies retained standalone fallback. Total tracked commands INCLUDING missing GPU endpoints134039→119352, reduction14687 exactly equals fused count. Valid Sample count also falls14687; whole-process unknown endpoint identity bound9 explicitly retained. No source/GPUwork reduction, shader change or quiet performance claim. Visual inspection of capture2400 shows Gadd's lab conversation, confirming scene identity; it is not mansion Gate traversal.

One same-source six-case GL/OFF/ON/ON/OFF/GL timing bracket is underway. Color seed and exact rawcache boundary stay1 in both Metal arms; only proven-depth-clear boundary toggles. Public defaults remain0. No stack/category/perdraw/timeline clocks in timing; only own-task/allthread snapshots0/2400/2800. A source-only generated timing draft renamed the raw-cache flag accidentally; review caught and corrected it before sourceREADY/release/native, original draft preserved. Comparison acceptance requires totalprocessCPU beyondrepeatdrift and frame-tail/guest-work correctness; command reduction alone is not enough.


## Quiet comparison result and retained limitation

The first GL native control completed but the timing runner failed its auxiliary thread reader: it had enabled thread snapshots only for Metal. Original failed CASE/RESULT remain untouched. Its strict taskCPU reader and native settings/input/audio/frame/ledger data had passed; offline selected bothLCD/state/work/file comparison passed. A separately source-reviewed continuation reused this actual primary control (no duplicate native run), explicitly marked firstGL perthread detail UNSAMPLED, enabled thread snapshots in BOTH renderers, and ran only the remaining five cases. No six-case allthread closure claim is made. The first offline preparer asserted against the verbose exception path, but the receipt stored only FileNotFoundError repr; its source-only failure and corrected exact missingfile check remain preserved.

| Metric | Metal OFF1/OFF2 | Metal ON1/ON2 | OpenGL first/final |
|---|---|---|---|
| Total process CPU ms/ref |17.820925 /17.789695|17.391935 /17.477940|16.076238 /16.189440|
| Owner CPU ms/ref |13.628994 /13.613002|13.425742 /13.496908|8.979107 /9.020300|
| Kernel CPU ms/ref (included in total) |3.915456 /3.895799|3.727882 /3.742798|1.876643 /1.831053|
| Mean elapsed refresh ms |16.664562 /16.665744|16.664167 /16.630280|16.607730 /16.606345|
| p99 elapsed refresh ms |16.847416 /16.845250|16.817041 /16.796625|17.508417 /17.330333|
| Worst elapsed refresh ms |18.600792 /18.727542|18.564750 /18.668042|17.837084 /18.511917|

Mean totalCPU17.80531→17.4349375, saving0.3703725ms/ref(2.0801%). Closest separation0.311755ms exceeds max Metal repeatdrift0.086005ms. Owner saves0.159673ms/ref, otherthreads0.210699ms/ref; kernel (overlapping those thread totals) saves0.170288ms/ref, never add it again. Mean instructions134.457M→132.471M, about1.48% less. BothON frame tails remain within OFF drift; mean-refresh improvement is not beyonddrift, and this capped late scene is already near60refresh/s. CPU headroom is the measured win. Cold/wholeboot still has about1s Metal worst refresh; no claim this fixed startup shader hitches.

Final GL available thread snapshots identify9.0203ms owner and6.324565ms dominantworker; otherCPU≈0.845ms. MetalON owner13.43–13.50 plusotherthreads3.97–3.98 still costs more totalCPU than GL. This remains the next runtime/resource/submission target; do not present nativeMetal as lowerCPU than GL yet. Crossrenderer precision differences remain as previously documented, no new pixel regression. All selected same-renderer bothLCD/state/work/files and repeated outputs pass; guest work matches across renderers.

Three dependent flags keptON in the PRIVATE M1 preset only: FUSE_COLOR_IMPORT_DRAW, DEFER_PRIVATE_IMPORT_CACHE_LOOKUP, KEEP_IMPORT_FOR_PROVEN_DEPTH_CLEAR. Public source defaults and installed apps remain unchanged. Originalpreset archived before change; prior sourceREADYs remainclosed. Next isolated target is the remaining real depth imports(797/400refreshes) paired with color initialization, retaining every checked import kernel and validation receipt.


## Follow-up: real checked color/depth import sharing

Private source3b616f4 stages defaultOFF JOIN_COLOR_DEPTH_IMPORT. For1x/serial/originalcheckedasyncdepth with a pending private color initialization, no draw/copybatch and disjoint full guest source ranges, the existing color command is moved into a strong local before any reader callback. The original depth ResolveBytes and EncodeDepthImport append to that command. Original depth error buffers, PicaMetalValidationReceipt and transitive producer/source validation remain attached to normal Track. Original proven-clear route remains unchanged; clear/alias/unsupported cases use standalone fallback. Every original import kernel still executes; only a submission boundary is removed. The previous three verified private flags stayON in controls.

One actualON native replay completed3000refreshes, native0/reaped/groupempty and selected frozen bothLCD/state/work/files exact. Its post-native checker then hit KeyError(phases): a loop had shadowed baseline old with the frozen reference CASE, which lacks phase data. The original failure/source remain unchanged. A new bounded owned1.7s CPU-only postexit analysis used explicit cases[off], recomputed the remaining original checks from retained files, and passed. No native/engine/CPPreader retry was run.

5687joined imports, original clearfusion14687 and proven-cleardecisions14692 unchanged; original checkeddepthimports5687, checksPASSED5687, FAILED0. Total tracked commands INCLUDING missingGPUendpoints119352→113665, exact reduction5687 equalsjoins; validSample delta agrees within explicit missingendpoint bound. Selected bothLCD/state/work/files match retained control as well as frozen Metal. This is correctness/count evidence, not a timing result. A fresh six-case same-source GL/OFF/ON/ON/OFF/GL timing bracket is underway with allthread snapshots enabled correctly for BOTH renderers; newfeature remainsOFF in the private preset pending totalCPU/frame-tail results.


### Real-depth sharing timing complete: leave OFF

Fresh source3b616f4 six-case GL/OFF/ON/ON/OFF/GL completed, all six native exits0/reaped/groupempty, all six strict task/thread reports present and selected same-renderer bothLCD/state/work/files exact. Every nextcase waited for prior gates. Original three private flags1 bothMetal arms; onlyreal-depthjoin varied. No perdraw/category/timeline/stack profiler in timing.

Total CPU OFF17.511570/17.404670, ON17.313380/17.294360ms/ref. Mean reduction0.15425ms, but closestseparation0.09129ms is LESS than OFFdrift0.10690ms: performance acceptanceFAIL, flagremainsOFF. No retry/sweep/loosercriterion. Retiredinstructions132.435/132.394M→131.889/131.896M and kernelCPU3.74679/3.71884→3.64831/3.65439ms improve beyond their own repeatdrift, but those are not substitutes for the required totalCPU gate. Ownerclock differences and thread-snapshot sums are separate read points; retained residuals must not be treated as identically timed clocks or added twice.

Mean refresh OFF16.66534/16.66507, ON16.66559/16.66582ms; p99 OFF16.86954/16.80583, ON16.80242/16.79900; worstOFF18.61363/18.66525, ON18.62863/18.57396. The capped scene does not demonstrate a meaningful mean-frame improvement. GL CPU15.93230/15.99207 remains lower than nativeMetal; no claim Metal beats it.

Firstverified0.37037ms CPUwin staysON. Caller/source accounting implies3188freshcolor targets plus3188freshdepth targets per400scoredrefreshes (15.94textures/ref), regardless of submission sharing. Retained old stack profile exposes IOGPUResourceCreate and buffer/texture creation, but these wall-stack observations do not assign exclusiveCPUms or establish allocation as the dominant remainingcost. Next evidence should distinguish resource creation/retirement from submission preparation, with CPU-specific sampling rather than another blind batching flag or unsafe resource reuse.


### CPU-specific follow-up (not another GPU trace)

A new Time Profiler plus Points of Interest capture is staged for optimizedprivateMetal first, GL only after usable CPU/PID/boundary tables pass. Existing source markers2400/2800 align the score; no engine changes/build or newseed. The verifiedthreeflags stayON and real-depthjoinOFF. Attach aftercapture1600, natural21s recording;55s capture/save deadline plus owned cleanup, soft-polled128MiB logical/1GiBallocated limits with explicitpossibleovershoot. No target-exit SIGINT while saving. Default hostMac with ownnativePID only, no mobiledevice access. This is distinct from the failed Metal System Trace and raw importer, which remain closed/preserved. First xctrace template discovery in restricted filesystem failed trying its normal cache; properhost discovery then succeeded before any native capture.

[Apple's CPU profiling guidance](https://developer.apple.com/videos/play/wwdc2025/308/) explains timer-based sampling of running threads and warns about cadence aliasing. [CPU bottleneck guidance](https://developer.apple.com/documentation/xcode/addressing-cpu-bottlenecks) separates code correlation from instruction-level bottleneck counters. The new trace remains invasive/statistical and does not establish every closed-source driver action, exclusive kernel attribution or physical GPU utilization. Do not convert the old sample's parked-thread wall stacks into CPU milliseconds.


### Actual CPU profiles complete: ownership, submission and inactive diagnostics

The first Time Profiler recording produced CPU rows but no selected markers: the existing log category was `Replay`, while the template subscribed to `PointsOfInterest`. Its failed marker gate remains closed. Observer-only source edab059 changes that category literal, preserving the existing three opt-in markers and all guest/GPU work. The corrected Metal profile passed its exact-marker/native gates before GL was released. Both actual profiles completed with clean owned process groups and exact selected same-renderer LCD/state/work/files. No raw trace, environment table, ROM or guest data is published.

The first post-exit marker parser failed to resolve an XML string reference; its failed source and analysis receipt remain preserved. Analysis-only reference resolution passed on the retained capture; no duplicate native replay. An earlier broad parser's JIT-ancestor-first categorization was corrected before the exact-window analysis, so graphics callbacks are not charged to guest JIT simply because a JIT ancestor appears in their stack.

The actual timer samples cover refresh boundaries 2400 to 2800: 7,030 running-thread samples for Metal, 6,494 for GL, with no waiting-thread samples and no kernel call stacks. Metal's exclusive groups include authority/retirement 15.52%, submission 11.52%, vertex capture/equality 8.56%, material preparation 8.32%, and resource creation 2.65%. The Metal-specific grouping is not a comparable GL layer accounting. Inclusive Metal symbols include SurfaceWriter::Status 9.06% and GuestAuthority::Publish 7.14%; their intersection is 4.77% and must not be added twice. These percentages are statistical sample weights, not measured API durations or recoverable savings.

This makes repeated completion-graph inspection a stronger next lead than assuming allocation dominates. Every publication range and completion/failure check must remain valid. A pending result cannot safely be cached, and malformed uncommitted predecessors can fail transiently. Any future sharing needs a sealed committed producer/validation contract, failure propagation before authority mutation, and negative tests for predecessor errors and pending transitions. No such replacement has been implemented or accepted here. Previously rejected completed-writer caching and publication deduplication remain closed.

The profile also exposed avoidable thread-local access in ScopeQueueWork even when frame-cost diagnostics are disabled. Source 9ba16f7 makes both TLS save and restore conditional on enabled profiling; a private compatibility flag reproduces the old disabled behavior for the matched control. Requested diagnostics retain nested labels, exception restoration and thread isolation. The actual-header component passed all four profiling/compatibility combinations. Its first fixture failed because the build guard strips CARA variables; the fixture now sets its own mode before first static access, with no production-header correction. Both receipts are retained. The separate six-case native timing bracket holds all required GPU work, checks, CPU/timers, pacing, and the three already verified private import flags constant. No speed claim follows from a profile weight or component result alone.


### Disabled diagnostic TLS timing closed: no accepted speed claim

All six native cases completed with exit0/reaped/owned-group-empty and all selected same-renderer bothLCD/state/work/files exact. Crossrenderer guest state/work/files matched; previously documented upperLCD precision differences remain. Component behavior for enabled diagnostics also passed. This is correctness closure, not a performance acceptance.

Total processCPU OFF33.215303/21.278798, ON20.340193/24.324255ms/ref, GL18.294095/17.402683. Closest ON/OFF separation is negative(-3.045458ms) and Metal repeatdrift11.936505ms; no reliable saving. Instructions OFF137.237/135.047M, ON133.469/131.622M: closest separation1.578M is smaller than repeatdrift2.190M, also insufficient for the chosen gate. First OFF scored only71.5% of sampled taskCPU on performance cores, other Metal cases94.9..95.8%. Observed background services occupied about1.64..1.88cores in a broader capture-to-exit interval, not the exact ROI. These observations show an uneven host context; they do not assign a causal duration to individual daemons or establish the patch improves speed. No process/service was stopped except owned test jobs.

No repeat, threshold relaxation or owner-only benefit claim. Private preset explicitly retains legacy disabled bookkeeping with CARA_METAL_LEGACY_DISABLED_QUEUE_SCOPE=1; all source, failed fixture, actual-header component, build and native receipts remain preserved. The earlier validated0.37037ms/ref totalCPU saving remains ON. Public defaults, installed apps and main are unchanged. Next work should reduce the proven ownership/submission cost using a correct committed-producer contract, with independent failure/transition tests before another native experiment. The current profile does not justify dropping checks or caching pending completion states.
