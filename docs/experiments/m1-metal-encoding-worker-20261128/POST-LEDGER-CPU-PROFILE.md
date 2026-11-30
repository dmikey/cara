# M1 post-ledger CPU gap: submission and transfer resources

The accepted native Publish ledger remains ON in the private build, with the three accepted import fixes and pacing. The last sampler-free six-case comparison measured Metal17.101 versus OpenGL16.165ms total CPU per refresh on average: a0.936ms gap. This is summed process CPU, not elapsed frame time. We do not add it to a GPU duration or treat the larger owner-thread difference as recoverable renderer overhead.

## Fresh matched CPU profiles

One Metal profile and then one OpenGL profile ran on the same source6f6753994b3bb0c88165dd3a3ad777db12377aab and tested binaries. Each used JIT, fixed CLK100, sound,1x, frame skip off, normal GL worker, serial native Metal and fixed foreground33. The existing three public-frame signposts aligned CPU samples to exactly refresh boundaries2400..2800. Metal exact-ROI/PID/correctness/recorder gates passed before GL was admitted. No engine build, shader probe, new save, GPU trace or changed guest work was needed.

Both native runs and owned recorders/exporters exited cleanly. Selected same-renderer both-LCD captures, state/ticks, workload and files matched their latest controls exactly. Both terminal composites were visually checked: ghost lab/vault scene above and the expected purple/maroon lower panel. This is not the mansion gate/fog scene. Existing upper-screen cross-renderer precision differences remain.

| Running CPU sample attribution | Metal | OpenGL |
| --- | ---: | ---: |
| Exact-window sample count | 7,885 | 6,653 |
| Submission category | 13.09% | 7.79% |
| Resource creation category | 3.21% | 0.02% |
| Leaf memcmp across all callers | 4.74% | 4.25% |

These percentages are statistical CPU sample weights, not API durations or exclusive recoverable savings. Kernel call stacks were disabled. A user-space IOKit trap identifies the submission entry path but does not describe every kernel operation inside it. The Metal instrumented process counter rose to19.990ms/ref versus its quiet17.101ms/ref mean; GL was16.342ms/ref in its profile. Therefore the profile difference must not replace the quiet0.936ms gap, and the table cannot divide that gap precisely into milliseconds. Category denominators differ; simply pushing a percentage below7.8 is not the acceptance test.

## Concrete callers

Metal's running submission stacks pass through `_MTLCommandQueue::_submitAvailableCommandBuffers`, `IOGPUMetalCommandQueue` and `IOGPUCommandQueueSubmitCommandBuffers`. These appear on native driver workqueue threads. OpenGL reaches the same submission machinery through `GLDContextRec::flushContext` on the normal render worker. The compatibility driver is doing real Metal submission work too; we need fewer necessary boundaries or cheaper submission, not merely a thread move. Neither capture provides a complete GL command-buffer census.

Resource creation points directly to `PicaMetalNativeDrawLane::AllocateBytes` from display transfers and texture copies, plus display staging and color attachment imports. The current AllocateBytes implementation calls the device's `newBufferWithLength:options:` on every valid request, using shared tracked storage. The most common sampled creation call chains are display output and copy output allocation. This gives a narrower first target than replacing every texture or allocator.

Native `MetalGuestAuthority::NativeSegments` and `ResolveBytes` still revisit SurfaceWriter/ProducerPredecessors status graphs during display-source resolution. Those read-side checks are outside the accepted Publish-only ledger. The old generic scan/raw-proof flags stay OFF: an older Pending command can hide a later error from FIFO retirement, so deleting these checks and relying on Present is unsafe. A new operation-local native-only proof would need its own failure and pending-transition gates before any reduction.

Metal's vertex-upload cache comparison alone appears in3.03% of sample weight. GL also spends3.14% in its own vertex-order reuse comparison, so the broad memcmp count does not support blaming the entire remaining gap on vertex equality. The previous snapshot and worker experiments remain closed.

## Next isolated work

1. Count actual transfer allocation request sizes and callers with a default-off bounded observer. This is staged for source review only; no new engine build or allocation census runtime has run yet. No per-event clocks or resource lifetime changes.
2. Evaluate allocation reuse only with exact resource lifetime and initialization. Apple's device allocation clears the buffer. Shared Metal heaps are supported on Apple silicon and can explicitly retain tracked hazards, but their resources must remain distinct/non-aliased and preserve zero initialization. No heap path is implemented or enabled by this report. Retain all authoritative writers and GPU consumers until their original lifetimes end; never infer reuse from Objective-C retainCount.
3. Classify the actual mandatory copy/display/guest-visibility submission boundaries before another batching change. Closed WAW-padding, real-depth-join and zero-activation copy/decode experiments must not be repeated or re-enabled. Any new change must lower total CPU milliseconds for the same guest workload without shifting the wait or worsening tails.

Apple references: [shared heap support](https://developer.apple.com/documentation/metal/mtlheapdescriptor/storagemode), [explicit heap hazard tracking](https://developer.apple.com/documentation/metal/mtlheapdescriptor/hazardtrackingmode), [non-aliased heap resources](https://developer.apple.com/documentation/metal/mtlheap), and [device buffer zero initialization](https://developer.apple.com/documentation/metal/mtldevice/makebuffer(length:options:)).

Source-ready SHA25685152a8214bda26631d16de4fbfa038dec636fb6f401cef4c3d159c8d846c673. `post-ledger-cpu-attribution.json` binds both results, exact CPU ROI exports and the retained-data-only analysis source. Raw traces, environment tables, ROM and guest data stay private. The first retained-analysis write lacked access to the results volume; the unchanged reader then saved successfully with proper access. No native replay or recording was repeated.

Later status: scoped integration and actual Luigi correctness have now passed; see [scoped transfer heaps](SCOPED-TRANSFER-HEAPS.md). Earlier source-only statements describe their historical gate. Matched performance is still pending.
