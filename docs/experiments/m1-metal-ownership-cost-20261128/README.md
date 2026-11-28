# M1 Metal: ownership validation and interval-update CPU

Private experiment after the verified pacing activity (3a25a40). Pacing activity and both checked row-gather fixes remain ON; the neutral UI-QoS inheritance stays OFF. The user authorized background daemons during testing; proper M1/installed-app/helper/gameplay-lock/compiler/owned-cleanup gates remain mandatory. No mobile or installed-app changes.

## Two independent candidates, default OFF

`CARA_METAL_REUSE_PUBLICATION_COVERAGE=1` asks a writer for a call-local contiguous range proof. Only an immutable raw-buffer MetalSurfaceWriter implements it, after its original whole-extent Covers passes. Generic and texture-only writers decline. Every publication stripe still validates literal nonempty bounds inside the proof AND makes its original Status call, retaining predecessor, validation-receipt and error checks. Writer changes reset the proof; no proof survives Publish. No RAM write-version, cross-generation, completion or current-authority inference.

`CARA_METAL_REPLACE_BOUND_REUSE=1` retains the actual std::map iterators produced by splitting the two replacement boundaries. The old Replace did two boundary searches to split, then two more to erase. The new branch uses two searches and the retained split iterators. Insertions preserve map iterators; erase returns the same successor. Materialized-range subtraction, replace order, identical-writer joins, gaps, checked lane and failure poisoning stay unchanged. Existing exact-node publication reuse stays enabled.

## Component gate

New candidate-specific fixture compiles the actual staged Authority.cpp and new writer interface, not a reimplementation. An independent per-byte owner/materialization model checks6000 mixed operations in each of OFF/coverage/bounds/both modes. Explicit cases cover same-node two-boundary splits, whole-map replacement, gaps, both-neighbour joining, descending/overlapping/mixed writes, maximum physical boundary, partial materialization and scratch export, wrong-lane rejection, invalid/null/empty ranges and persistent fault poisoning. A producer that fails on the second stripe must still be queried and rejected. Counters prove every original Status call remains and certificates are rebuilt between publications. This is CPU semantics, not native GPU timing or all-game proof. The previously closed row-planner/tracker suites were not rerun.

All four modes passed. The private engine built at459b6b7 after archiving the verified pacing products under work/pacing-verified-3a25a40. Both Mac targets and actual binary audits passed. Neither candidate changes the GPU libraries, guest settings, draw count/order, reference/quaternion work, sound or emulated hardware clocks.

## Runtime design

One five-case exclusive-CPU series: OFF / coverage / bounds / both / OFF. Same binary,3000-refresh normal boot and existing input schedule. Score2401..2800, captures800/1600/2400/3000. JIT,CLK100,cap100,1×,all four cores,SDL sound,full required GPU work, software vertex0, skipped draws0. The CPU categories are separate from detailed phase clocks; no detailed phase profiler is combined. Every case must match retained selected guest state, work, files and both LCD pixels; stop first failure and preserve, no automatic native retry. Return control exposes drift. This is not the counter-free renderer comparison; candidate selection and that comparison follow the actual CPU results.

Local source-ready OWNERSHIP-COST-CPU-SOURCE-READY.json SHA ec52746036644aec106a2e0cf0dbbf6b1ca0c26e9f4f161fb2ab1de179ec177d binds exact sources, binary hashes, harness, component/build gates, local ROM and references. No ROM, save or image payloads are committed. Exact local evidence is under /Volumes/Fast/CaraBuild/cara-m1-metal-results-20261127.noindex.

## Isolated CPU result and selection

All five processes exited0/reaped/group-empty, cleanup[], and passed exact selected state/work/files and four both-panel capture comparisons. These are instrumented exclusive-CPU measurements, not counter-free gameplay timings.

| ms/refresh | OFF first | Coverage | Bounds | Both | OFF final |
| --- | ---: | ---: | ---: | ---: | ---: |
| Publication validation | 0.62010 | 0.57209 | 0.88423 | 0.57064 | 0.63278 |
| Map update | 0.50852 | 0.48269 | 0.51901 | 0.48554 | 0.50683 |
| Owner CPU | 20.79686 | 20.22952 | 22.90387 | 20.57803 | 20.68530 |
| Process CPU | 26.39848 | 25.22042 | 28.81826 | 25.58229 | 25.84641 |
| Mean refresh | 22.27327 | 21.25057 | 26.11670 | 21.55932 | 21.74076 |
| Worst refresh | 115.19283 | 29.70221 | 202.86075 | 28.56338 | 31.28229 |

The coverage cases reduced validation by at least0.04801ms against both OFF controls; OFF validation drift was0.01268ms. Map-only did not reduce raw map cost against either OFF control. Both was no better than coverage alone for map update. Therefore bound reuse stays OFF; there is no measured map-optimization gain. Broad CPU variation, including the map-only run's unrelated validation increase and long tails, prevents assigning all global CPU differences to this small change. The CPU profiler itself adds substantial overhead relative to counter-free replays.

One source-frozen GL/MetalOFF/MetalON/MetalON/MetalOFF/GL comparison now isolates coverage in counter-free gameplay, keeps bound reuse0, and retains pacing activity1 plus both row gathers1 in every Metal case. No pacing CSV or detailed phase/CPU clocks. Source-ready SHA a64e946b50d88631f261d6be04da44103de17c82bb99589c26e35b065afaf5e3. Use both repeated OFF controls and ON repeats before claiming a process CPU win. Cross-renderer LCD numerical differences remain explicitly reported rather than claiming exact top-panel parity.

## Counter-free six-case result: no global win proved

All six complete correctness/cleanup gates passed. Pacing activity and both row gathers stayed1 in ALL Metal cases, bound reuse0. Coverage was0/1 only. Score2401..2800; same exact guest work and selected output checks. This loaded comparison does not prove a global CPU gain:

| ms/refresh | GL first | Metal OFF1 | Metal ON1 | Metal ON2 | Metal OFF2 | GL final |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Mean | 16.80328 | 18.66457 | 18.57504 | 20.73259 | 22.84525 | 16.60630 |
| Process CPU | 16.84451 | 20.78050 | 20.18422 | 22.33437 | 22.85416 | 16.57202 |
| Owner CPU | 9.31828 | 15.81401 | 15.40141 | 16.48706 | 17.21568 | 9.23936 |
| Worst | 82.07121 | 23.87296 | 22.83521 | 257.42221 | 34.14888 | 19.25867 |

ON2's worst frame2540 used35.1377ms owner CPU and54.855ms process CPU during257.422ms elapsed. Most of that elapsed time was outside owner CPU, but this observer cannot identify whether it was pacing, GPU waiting, host scheduling or another wait. No daemon/driver causal attribution. The earlier scoped activity reduced particular65ms sleeps; it is not a guarantee against every later stall.

OFF-to-OFF process CPU drift2.07366ms and ON drift2.15015ms swamp this candidate's0.05ms scoped validation saving. No overall CPU/throughput claim. Coverage remains an isolated validation improvement; it is not evidence that the GL gap is closed.

## Rule out an obvious build effect

The preserved pre-change3a25a40 products were compared parent/newOFF/parent with both row fixes and pacing ON, coverage/bounds0 and no detailed clocks. Parent source identity was verified against committed source hashes and the preserved binary/library audit; Metal's launch flags do not read source at runtime. All selected state/work/files/LCD checks passed.

Parent process CPU21.0141→18.1512ms varied by2.8629ms; newOFF measured23.6503ms. Its2.6362ms excess over the higher parent control was smaller than the parent drift. This cannot isolate a small build regression, and the old binary itself also displayed a133.965ms outlier. Do not assert either an unexplained permanent new-build slowdown or a proven regression-free performance result from this series. Source/library/required-work identity checks remain explicit.

## Fresh CPU stack and cache evidence

A NEW2-second/1ms-interval sample after capture2400 used the current build, both row fixes, pacing1, coverage1 and bounds0. It passed all four both-LCD comparisons and full selected state/work/files. Native and separately owned sampler exited0/reaped/group-empty. It is not a timing or utilization benchmark. The old pre-shared-row/pacing profile is historical, not current attribution.

The fresh stack still contains ImmutableVertexTexture byte comparisons, CaptureMetalRawIndices/current guest reads, DecodeTexture and command/predecessor checks. The retained same-replay detailed cache counters are decisive against guessing that cache capacity is the main problem:553915 hits/2391 misses (99.57% hits),4910284288 compared bytes over400 refreshes (12.28MB/ref), but only4896768 transported bytes. The recorded compare host span is0.45645ms/ref; guest-read span0.56781ms/ref. They are elapsed diagnostic scopes, not exclusive CPU values or GPU time. Do not add them to their parent categories or mix their absolute timing with newer counter-free runs.

A larger input cache is not justified by those miss counts. Current exact comparisons remain required without a complete RAM-write version contract. A native input snapshot proof must prove current bytes and lifetime, not merely an address or lack of observed invalidation.

## Normal GL render-worker CPU measurement

The first proposed combined GL profiler was correctly rejected by StartCommandQueue BEFORE game boot: CARA_NATIVE_TIMING_COUNTERS conflicts with normal transactions. Exit2,0.175s process CPU,reaped/group-empty,cleanup[]. Original runner/source-ready/failure retained. The safety guard was not removed, and the render worker was not disabled.

A revised supported observer uses only existing boundary owner/process/actual-render-worker CPU clocks and queue drain, with detailed/category/bookkeeping timers and GPU-completion queries OFF. Both scripts and their distinct manifests are preserved. It measured the same600-refresh2400..3000 lab segment; its425412 draws,7165 command lists,7164 display transfers,5970 texture copies and9552 fills matched the next counter-free Metal replay exactly. All3000 selected guest state/work rows, guest files and four same-renderer both-LCD captures passed. Cross-renderer top numerical differences remain, so no exact top parity claim.

| CPU ms per refresh, same600-reference segment | OpenGL | Metal |
| --- | ---: | ---: |
| Emulation owner, common ledger | 9.20682 | 14.26700 |
| Whole process, common ledger | 17.62748 | 18.41689 |
| Actual GL render worker, boundary clock | 7.65080 | not a corresponding native worker measurement |

The actual GL worker is INCLUDED in process CPU. Owner, worker, GPU and wall intervals must not be added to process CPU. This diagnostic pair finds5.06018ms more owner CPU in Metal but only0.78941ms more TOTAL process CPU. Work placement/parallelism therefore matters alongside redundant preparation. This is one sequential loaded pair with a disclosed GL boundary observer, not proof of a stable0.789ms gap, a speedup versus prior400-refresh figures, or permission to move the same wait and call it faster. The Metal400-refresh summary was16.66418mean/17.00104p99/19.98025worst, owner13.61058/process17.72470ms.

The retained GL stack includes AppleMetalOpenGLRenderer and AGX; both routes already reach Apple's driver stack. The native API alone does not remove resource preparation or validation. The next larger target must distinguish immutable preparation, encoder/driver work and required guest-visible synchronization, and measure whole-process CPU plus end-to-end frame tails. A worker redesign must preserve the authority lane, retained snapshots, commit/failure receipts and every guest-visible dependency; thread relocation alone is not a CPU saving.

Power check: AC power; no power setting was changed. No M4/iPhone/Android/app/default/volume/service action. Original GLSafe/default policies are retained. Bounds and page hints remainOFF after their actual negative gates; no cache-size or queue-depth sweep was performed.

## Keep the scoring windows distinct

The latest common400-refresh score2401..2800 is GL mean16.60496/p9917.10450/worst17.95358, owner8.95240/process15.92822ms; Metal mean16.66418/p9917.00104/worst19.98025, owner13.61058/process17.72470ms. Process CPU gap remains1.79648ms here. The600-refresh topology segment above has a different workload mix: its0.78941ms process difference must NOT be advertised as halving the old400-refresh gap. Nor do the observed tails establish a statistical Metal-over-GL win.

Private preset decision: retain coverage1 for its separately verified validation-category saving only (about8%,0.048ms), with no confirmed whole-process/frame improvement claimed. Keep map-bound reuse0 and pagefilter0 after their negative/inconclusive net gates. Both row gathers and pacing remain1; new QoS inheritance0. The current private recipe records that limited claim explicitly; public/installed settings remain unchanged. All owned jobs finished and volumes/services were left alone. Source and tested findings are preserved on review/archive branches rather than promoted as a production speedup.

Policy audit: the native Mac already enables its command-local uniform reuse, exact LUT images, pending depth export and shared Apple defaults. The direct-export/retirement overrides in this harness match those options' defaultOFF behavior; two older override names no longer have code consumers. The wider deferred compute package is deliberately opt-in and conflicts with the older uniform-upload mode; flipping a single knob would not establish parity or performance. The older Xenoblade raster-state and two-entry uniform experiments were consulted and not rerun unchanged. Cache hits, copied bytes, compared bytes, owner CPU, render-worker CPU, process CPU and elapsed waits remain separate evidence.
