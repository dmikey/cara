# Apple vertex preparation: retained immutable CPU images

Private source bb81b61, derived from 3c7c549. Not a public default or a demonstrated speedup yet.

The warm Luigi lab profile reported zero shader translation, native library, or pipeline creation calls in refreshes 2401–2800. Existing serial raw vertex capture read guest RAM into a temporary image, followed by the immutable GPU input cache comparing that image to its retained CPU bytes. The candidate compares every current RAM range directly with a retained immutable CPU image, also checking the constants and zero padding. A hit supplies that same immutable image to the original input cache and original draw validation. Index reads, triangle order, quaternion reference evaluation, shader code, GPU work and guest timing remain unchanged.

This is CPU copy reuse on Apple unified memory, not a claim that guest memory can be passed to the GPU without an ownership boundary. The reusable object owns an independent immutable allocation. It never retains a guest RAM view. Pending overlapping attachment writes, texture-copy batches, GPU-owned memory, unavailable RAM views and byte mismatches use the original coherent capture. Worker encoding is excluded. Cache entries can be evicted without invalidating a pinned image; each live RAM view is consumed before asking for another one.

## Verification before timing

The actual new production helper passed an independent flat capture oracle, 94 negative cases, every-byte RAM/constants/padding changes, callback scratch reuse and pinned-allocation lifetime checks. The first engine build failed because video_core.h was included before its shared integer typedef dependency; the failed build and source hashes were retained. An explicit common_types.h include corrected the build without changing the algorithm or repeating the closed helper tests. Metal and OpenGL private binaries then built and passed their source/JIT audits.

One diagnostic normal-boot Luigi replay completed 3000 refreshes. On every reuse hit it also executed the original full capture and compared the complete image. All 1,389,190 hits matched; 1,575,935 candidate probes covered 20,316,254,208 reused bytes. Selected both-LCD captures, guest state, work counts and guest files matched the retained same-renderer control. The diagnostic still performs the original copies and cannot establish a performance benefit. This is selected-output validation, not a proof of all guest RAM or VRAM.

A single same-binary OFF/ON/ON/OFF timing bracket with OpenGL bookends completed with all selected correctness gates passing. All cases use JIT, CLK 100%, all guest cores/timers, SDL sound, 1x, frame skip off, pacing on, fixed foreground scheduling and the original GPU workload. Diagnostic shadow capture and per-draw timing are off. Own-task counters cover the exact late-scene boundaries. Judge total process CPU and instruction deltas against repeat drift; an owner-thread-only reduction is insufficient. The performance candidate is rejected for promotion: instruction counts increased and CPU timing did not clear control drift. No cold shader hitch claim.

Raw receipts and failed builds remain under `/Volumes/Fast/CaraBuild/cara-m1-metal-results-20261127.noindex/`; the adjacent JSON summary binds the actual shadow receipt.

## What GLES currently does better, and what is measured

The exact-boundary task-counter comparison found about 20–23% more retired process instructions on native Metal than OpenGL, depending on the controlled series. This is a task-wide CPU-work difference, not evidence that all of it is Metal driver work or that instructions have equal cost. Performance-core residency and cycles per instruction also changed under host contention; matched scheduling controls did not establish a scheduling-only fix. Keep the latency activity pacing fix, but do not attribute the graphics gap entirely to core placement.

* Vertex preparation: Metal performed a complete temporary capture followed by immutable-cache equality. The retained-image experiment above addresses that duplicated CPU work; it does not remove current-memory validation or offload emulation instructions to the GPU.
* Ownership bookkeeping: exact duplicate color-and-depth publication consolidation removed 725,926 records in a replay. A separate matched bracket reduced retired instructions consistently by roughly 1.7–2.1%, but total CPU savings did not clear repeat drift. Keep it private/default off rather than present lower metadata counts as a gameplay win.
* Submission and thread handoff: moving encoding onto a worker reduced owner-thread CPU but increased total process CPU. Batching, compact packets, prepared inputs and retired-completion variants were measured separately. They have not beaten the serial control. Increasing queue capacity without observed capacity pressure is not justified.
* Apple resource dependencies: immutable upload buffers and linear texture views are CPU-written/GPU-read. Existing private untracked-upload controls are a candidate for a separate test, subject to auditing all writers and aliasing. Arena pages already remain leased until their command completes, including error checks. The SDK states that untracked resources require manually managed encoder dependencies; this is not permission to remove waits from GPU-written resources. No new untracked-resource result or default change is claimed here.
* Cold compilation: runtime translation/library/pipeline calls were zero only in the selected warm window. First-use translation and native pipeline creation remain separate startup targets. A warmed CPU improvement cannot be presented as a cold shader-hitch fix.

The private replay is native Metal rendering; the OpenGL control is a separate binary/case. Remaining CPU work includes guest execution, validation and renderer bookkeeping. Calling a path Metal-only does not imply those tasks can all move onto GPU kernels, or that Metal will automatically outrun the mature GL implementation.

## Completed timing bracket

| Case | Total process CPU ms/refresh | Retired instructions/refresh | Performance-core CPU fraction |
| --- | ---: | ---: | ---: |
| gl-first | 17.05175 | 114,158,031 | 0.9880 |
| metal-off-1 | 21.83663 | 133,738,952 | 0.9264 |
| metal-on-1 | 18.99637 | 138,266,671 | 0.9886 |
| metal-on-2 | 20.81394 | 140,238,372 | 0.9616 |
| metal-off-2 | 24.65120 | 135,524,697 | 0.9002 |
| gl-final | 20.63999 | 113,288,164 | 0.8783 |

Both ON instruction counts exceed both OFF (even the closest comparison is 2.02%). The OFF CPU controls drifted 2.815 ms; the ON repeat drifted 1.818 ms, and the OpenGL controls drifted 3.588 ms. Lower ON CPU than the slow controls is insufficient to establish a win. The candidate stays private and off. It demonstrates the importance of checking total instructions: avoiding memory copies can still lose to additional matching and lifetime checks. The exact additional cost is not yet assigned to any one helper operation by a matched exclusive profile.
