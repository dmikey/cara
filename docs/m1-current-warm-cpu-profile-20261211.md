# Current M1 Metal/OpenGL warm CPU diagnostic, December 11, 2026

Both actual native runs, recordings, exports and strict warm-ROI/kernel gates passed. This is a diagnostic under host load and Time Profiler, **not a quiet performance win or an activation decision**. Public GL/GLES selection and installed apps were unchanged.

The same frozen fdf6e088 Mac build ran JIT, fixed guest CPU100%, all four timers, SDL sound, 1x, 100% cap and frame skip off. Metal retained packing/cache24 and accepted private renderer settings, with existing bytes-only transfer ON; query and fragment experiments stayed OFF. Each renderer ran once, with a fresh local Cara shader cache and unknown driver-private warmth. Normal boot covered smoky title/introduction/Gadd lab, not mansion Gate traversal. Selected same-renderer both-LCD pixels, persistent bytes and shared0..3000 guest state/work records matched retained controls. OpenGL normally emitted an additional terminal refresh3001; no identical whole-process GPU workload claim is made.

## Exact warm window 2401–2800

| Metric | JIT Metal | JIT OpenGL |
| --- | ---: | ---: |
| Process CPU ms/ref | 23.587078 | 17.399978 |
| Owner CPU ms/ref | 17.094621 | 9.377853 |
| Process user CPU ms/ref | 17.455765 | 15.071229 |
| Process kernel CPU ms/ref | 6.131303 | 2.328747 |
| Elapsed p50 ms | 20.133938 | 16.665917 |
| Elapsed p99 ms | 27.509917 | 19.273250 |
| Worst ms / refresh | 29.514125 /2542 | 32.934333 /2655 |
| Slowest120 mean ms | 21.733593 | 16.837713 |
| Retired process instructions/ref | 127.573M | 112.966M |

User/kernel times use each actual process's raw RUSAGE_INFO_V6 ticks and recorded125/3 Mach timebase. Process CPU includes owner CPU and kernel CPU; do not add these scopes. Metal's accepted complete queue-policy windows covered360 warm samples, averaging0.000903 ms queue wait/sample and zero arena wait. Those samples do not cover all driver/GPU dependencies. The observed CPU gap is not the previous quiet gap and cannot establish a regression or candidate benefit.

## Actual CPU/kernel sampling

The native process and exact owner-thread signposts at2400/2800 bracketed complete Running-only coverage. Actual TOC confirmed kernel stacks on, waiting/context-switch/high-frequency sampling off. Metal yielded9373 samples, including6850 owner and963 genuinely resolved kernel-bearing samples. OpenGL yielded6871, including3753 owner and218 resolved kernel-bearing samples. Both native and recorder sessions were empty before exports; export/reader receipts and raw hashes gate the second backend.

Submission-path exclusive statistical weight was1231/9373 (13.13%) Metal versus545/6871 (7.93%) OpenGL. Per400 matched guest refreshes this is3.0775 versus1.3625 statistical weight-ms/ref, **not measured submission duration**. Resource-creation heuristic weight was267 Metal; zero OpenGL matches in that heuristic does not prove zero OpenGL resource creation.

The more useful source lead is shared policy access. Of250 Metal owner leaf samples in `_tlv_get_addr`,128 resolve to `gpu_completion_policy` wrapper/WritePicaReg, while only8 resolve nearest EncodeUploadedDraw. OpenGL has198 owner TLV leaf samples,163 in that policy path. A local open-pass alias is therefore not the largest evidenced target. Mali independently found the same policy access family in51/65 emulated-TLS/pthread getter samples.

## Reuse the existing shared fix

The Mali branch already contains `CARA_PICA_COMPLETION_POLICY_REFERENCE` (613a68d6; tested e0c2f4b3), default OFF. It resolves the same thread-local policy object's address once after BeginPicaCommandList and passes it to both scalar packet paths. Both original accounting points still read the live render byte; callbacks and policy assignments remain visible. It is not a boolean snapshot or a guest timing change.

The old Mali timing result is closed and confounded by3-versus5 remap paths; it is not an accepted isolated win. Its actual104-case scalar CPU oracle is reused only because the selected Mac scalar/parser source and exact oracle remain equivalent. The old fdf Mac binary lacks this option, so an environment-only toggle would be invalid. The core-only integration is a new source/build/correctness stage, not a measured Apple gain.

Retained native/profile source: source-ready ef1c9892..., exact fdf binaries and metadata in runtime-attempt-1. Offline analysis failures were preserved: owner-only leaves were initially compared against process aggregates, and the initial pair summary assumed equal terminal row counts. Corrected readers reconcile process weights first and explicitly retain OpenGL's extra terminal row. No native or profiler was repeated for those analysis corrections.

## Offline kernel callers: submission memory wiring is the stronger lead

A bounded offline pass over the existing two raw XML exports reconciled all 9,373/6,871 Running samples and all 963/218 genuine-kernel-bearing samples. Exact native PID and the already validated 2400/2800 boundaries are reused. A resolved symbol from the recorded system kernel is required before classifying a sample. Known IOGPU/AGX kernel-extension modules are excluded from the nearest user-driver heuristic; this is not universal user-mode provenance. Nearest application symbols are reported separately. No hardware or profiler was rerun.

| Exclusive kernel-bearing sample family | Metal | OpenGL |
| --- | ---: | ---: |
| Command submission origin | 711 | 181 |
| Resource creation or release origin | 143 | 0 |
| Other GPU/IOKit | 47 | 1 |
| Other wire/map/unmap | 13 | 0 |
| Generic Mach synchronization | 4 | 5 |
| Generic memory/VM | 1 | 3 |
| Other kernel | 44 | 28 |

These mutually exclusive categories sum to 963 and 218. They are **sample incidence, not CPU milliseconds, syscall duration, GPU utilization or allocation counts**. Zero matching GL resource samples is not proof of zero allocations. Subfamilies and origin axes below subdivide these same samples; they must not be added to the table.

All 711 Metal submission samples have asynchronous `_MTLCommandQueue _submitAvailableCommandBuffers` worker stacks without a synchronous Cara caller. Within those, 479 contain `IOGeneralMemoryDescriptor::wireVirtual`/`prepare`, `IOUnifiedAddressTranslator` or `pmap_iommu` frames. The corresponding GL submission count is 181, of which four contain those memory-wiring/mapping frames. This is a concrete difference in CPU stack shape, not proof that all of the measured kernel gap is recoverable.

On a separate origin axis, 498 Metal submission samples resolve AGX compute commands and 131 render commands; 82 do not resolve either command kind. GL resolves 127 render origins and no compute origin in this subset. The 498 compute and 479 wire/map counts are not asserted to be the same samples. GL's synchronous stacks reach its existing HostRenderQueue worker through blits and flushes. Metal's asynchronous workers do not identify the exact upstream display/texture/depth resource that caused a submission.

The 143 Metal resource-create samples are all on the emulation owner thread. Across owner kernel-bearing samples, the nearest application callers include `PicaMetalNativeDrawLane::AllocateBytes` (107), `AcquireTiledColor` (15) and `AcquireTiledDepthStencil` (10). These caller incidences are not measured per-allocation costs. The first is consistent with the current allocator at `pica_metal_native_draw_lane.mm:523`, which creates a fresh Shared+Tracked buffer.

The distinct source-backed next candidate is the already documented [fresh Private GPU byte-output design](experiments/mainline-20261207/private-byte-output-audit.md). It is source-only and unimplemented, unlike the closed published-output and depth scratch pools. A full GPU-authored output could keep a fresh immutable Private+Tracked backing and preserve the original strong authority leases. This changes CPU accessibility, not allocation count or reuse policy. It may reduce wiring, do nothing, or shift cost into required CPU readback. Private storage on UMA is no guarantee of faster execution.

Before implementing that candidate, count eligible dense full outputs and actual CPU export/readback requests by exact interval and generation. A typed exporter must validate all producer/predecessor receipts, stage only the requested aligned enclosing byte range into fresh Shared scratch on the owning queue, validate the new readback, and copy only the requested span. Partial coverage, RAM gaps, old padding and CPU-built buffers remain Shared. Global AllocateBytes replacement, stale-RAM fallback, pool sizing variants and weaker completion checks are excluded. The existing source-only design remains on HOLD until that lifetime/error proof and demand coverage are complete.

No new renderer fix or API-superiority claim follows from this offline classification. The current policy option remains default OFF, and the incomplete timing cohort remains closed.
