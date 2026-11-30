# M1 Metal: separating allocation from submission kernel work

The new kernel-stack recording identifies two distinct costs. On the emulation thread, `PicaMetalNativeDrawLane::AllocateBytes` is the nearest resolved Cara caller in 83 of 134 kernel-bearing samples. On other threads, 536 kernel-bearing samples include the Metal command-submission stack. This supports investigating transfer-buffer lifetime and reuse before increasing the vertex-input cache: `ImmutableVertexTexture` appears in only one kernel-bearing owner sample in this recording.

These are sample incidences, not allocation counts or measured API durations. The allocation and submission observations do not establish that particular resources caused particular submission mappings. The recording cannot establish a new speedup or a matched OpenGL difference.

## Recording and correctness

One private M1 JIT + Metal normal-boot replay completed 3,000 refreshes at fixed guest CPU 100%, native resolution, sound on, frame skip off and the accepted private pacing/dependency fixes. The exact analysis interval is refresh 2,400 through 2,800, bounded by guest-refresh signposts. Selected same-renderer LCD pixels, state, guest ticks, required work and guest files matched retained controls. This is the existing lab workload, not a new mansion-gate or fog-transition test.

Time Profiler recorded kernel stacks, without waiting-thread, high-frequency or context-switch sampling. The interval contains 6,874 own-process Running samples; 720 contain resolved kernel frames with genuine kernel binary provenance. All native, recording, export and original analysis jobs exited successfully with empty owned process groups and no forced cleanup. An independent review checked the recording and its hash bindings.

The conditional OpenGL recording stopped when an installed-app gameplay lock became busy. Only the owned native and recorder jobs were stopped and reaped. That partial recording is excluded. Subsequent read-only checks found the locks free; they do not identify the earlier holder. The frozen series is closed without retry.

## Retained-data attribution

A separately source-reviewed, bounded analysis read the retained XML once. It selected the exact native PID, Running state and half-open signpost interval, accepted only resolved genuine kernel symbols, and attributed each kernel-bearing sample to the nearest resolved frame from the exact Cara executable. Samples without such a frame remain explicit rather than being assigned a guessed caller. Counts reconcile with the frozen recording.

| Exclusive attribution | Kernel-bearing samples |
| --- | ---: |
| Emulation owner: AllocateBytes | 83 |
| Emulation owner: tiled-color acquisition | 11 |
| Emulation owner: TransferDisplay texture allocation | 9 |
| Emulation owner: surface-writer destruction | 6 |
| Emulation owner: checked depth export | 6 |
| Emulation owner: tiled-color encoding | 5 |
| Emulation owner: tiled-depth/stencil acquisition | 4 |
| Emulation owner: LCD scanout texture creation | 4 |
| Emulation owner: depth import | 3 |
| Emulation owner: publication, immutable vertex texture, ResolveBytes (one each) | 3 |
| Nonowner: no resolved Cara caller | 584 |
| Nonowner: host UI | 2 |
| **Total** | **720** |

Of the 584 nonowner samples without a resolved Cara caller, 536 include `IOGPUCommandQueueSubmitCommandBuffers`. Their kernel stacks include page wiring and IOMMU mapping/unmapping. Owner allocation stacks include memory-descriptor creation and mapping into the process. Inclusive symbol weights overlap and must not be added together. Multiple driver worker threads do not imply multiple Metal queues.

## Next candidate boundary

`AllocateBytes` creates a fresh tracked shared Metal buffer for each valid request when the rejected private heap experiment is off. The existing allocation census independently found substantial transfer-output and ResolveBytes staging requests; that older census is supporting context, not new per-call attribution from this recording.

Automatic heaps were already tested and did not meet the performance acceptance rule. Repeating a heap-size variant, increasing a cache blindly or moving encoding to another thread would not resolve the evidence here. The distinct source investigation is reuse of the actual buffer object across proven nonoverlapping lifetimes, or elimination of a redundant staging allocation while preserving authoritative bytes.

Any reuse must account for every producer and consumer, guest aliases, immutable writer snapshots, CPU readback, command errors and retirement. Producer completion alone does not prove all later consumers have finished. ARC retain counts and early aliasing are not a valid retirement protocol. No production change, build, runtime optimization, public default or app installation follows from this report.

## Evidence

- `SOURCE-REVIEW.json`: independent source-only review.
- `ATTRIBUTION.json`: exact source/gate/raw-sample bindings and the caller groups.
- `attempt-1/attribute.json`: one analysis child, 1.239 seconds, three host checks, exit 0, empty group and no forced cleanup.
- Raw trace, native receipts, source captures and guest data remain private.

## Additional public-API lead: explicit residency

Apple documents residency sets as a way to aggregate resource residency and prepare GPU-accessible memory before command submission. The local SDK exposes this on the existing Metal command queue API from macOS 15/iOS 18; this does not require adopting a Metal 4 command queue. [Apple residency guide](https://developer.apple.com/documentation/metal/simplifying-gpu-resource-management-with-residency-sets)

A bounded set covering an existing immutable working set could be a distinct way to investigate repeated residency work. This is a hypothesis: the recorded kernel stacks do not identify the mapped resource objects, so they do not prove that the immutable input cache causes those mappings. Sets do not supply hazard tracking and their mutation is not thread-safe. Any candidate must retain current encoder bindings, tracked hazards, error checks and resource lifetimes; it must bound retained memory, serialize mutation and include residency preparation in total CPU accounting. Merely moving that preparation earlier is not an accepted saving. [Apple residency-set contract](https://developer.apple.com/documentation/metal/mtlresidencyset)

No residency-set implementation, capability probe or performance run has occurred. Source and lifetime review come first.
