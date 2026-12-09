# M1 validated vertex-image reuse, 2026-12-09

Status: CLOSED, default OFF. CPU and selected-game correctness passed; performance adoption failed. Do not repeat this bracket or promote the option.
Default OFF (`CARA_METAL_VALIDATED_VERTEX_IMAGE=1` opts in).

The preceding current-main profile observed approximately1.29ms/ref vertex
preparation and1.35ms/ref draw upload, including0.66ms/ref cache byte comparison.
The cache compared12.276MB/ref despite almost99.6% hits. These are nested,
instrumented elapsed host scopes, not additive exclusive CPU time. Recent and
ordinal lookup hints were already active; this is not another lookup toggle.
The prior Private RGB565-output experiment is closed OFF and absent here.

Raw capture still reads every current guest index/vertex range through the
original owner/alias/error path. It builds the same constants and complete padded
vertex vector. Fresh allocation initializes padding to zero; retained staging
explicitly clears every gap and tail after copying the original constants and
reading all populated ranges. Only after every read succeeds can the closed
capture function construct an owning immutable image, with exact populated-byte
coverage. There is no public constructor, guest-page dirty shortcut or pointer
identity cache hit. GPU shader work, quaternion correction and full uploads on
cache misses are unchanged.

The prepared draw carries a strong const image lease. A retained/deferred draw
prevents reclaiming its CPU backing; the next capture may move out the vector
only with the sole image owner and the existing exclusive BindingStorage guard.
No CPU backing is recycled on GPU completion guesses. GPU cache textures retain
the existing independent buffer/texture lifetimes, tracked hazards, queue checks
and device/format/dimensions/stride/extent validation.

A cached shadow can use the shorter comparison only when it has the exact same
certified coverage. Every populated byte is still compared. Both complements
are proven zero; a changed coverage or unproved cache entry uses the original
complete comparison. A successful full comparison can certify that shadow for
future identical coverage. Source-span identity must match its owning image.
The original whole-image hash and fallback still apply when lookup hints miss.
Full CPU shadow and complete GPU upload remain on new cache entries.

`CARA_METAL_VERIFY_VERTEX_IMAGE=1` independently compares EVERY projected
true/false decision with the original full-byte comparison and aborts on any
difference. `CARA_METAL_VERTEX_IMAGE_WITNESS=1` reports projection count,
compared/avoided bytes, verified decisions and failures. Use both for correctness;
disable both for performance. This observer does not change GPU work.

New CPU helper gate:24011 checks over2000 generated images plus malformed cases,
ASan and UBSan, pass. Checks cover changed live bytes, range/extent/coverage
mismatch, retained-reader immutability and sole-owner reclamation. An explicitly
untrusted synthetic padding example demonstrates why the gameplay full oracle is
required. It is not evidence that arbitrary zero-complement claims are valid.
The initial standalone compile lacked the vendored Boost include directory;
component-attempt-1 is preserved, no test executed. Harness-only include fix,
unchanged production/test bytes, component-attempt-2 compile/test passed.

Required: exact-source JIT engine build; one normal-boot OFF/ON correctness pair
at guestCPU100/all4timers/sound/1x/pacing100/frameSkipOFF, with nonzero projection
and full-oracle agreement, identical guest work/state/files and both selected
LCDs; then one OpenGL-bracketed OFF/ON/ON/OFF comparison without the oracle or
witness. Judge total process CPU, owner CPU, native wall/lifetime CPU and frame
tails together against OFF drift. No default promotion or speed claim yet.

Local receipts: workspace outputs/cara-m1-validated-vertex-image-20261209.


## Actual M1 results: correct, no accepted CPU improvement

Tested engine **b26d62cf**. Actual Metal build17.318s and matching OpenGL build
0.569s passed with owned-session monitoring, no cleanup. The first build launcher
pointed to a nonexistent shader-source cache and stopped before configure/compiler;
that receipt is retained. Correcting only its path to the existing pinned cache
required no fetch or dependency rebuild. Attempt2 was the first actual engine
configure/build. The preceding experiment's exact products were frozen first.

One OFF/ON diagnostic pair passed at JIT, guest CLK100/all4timers, sound,1x,
pacing100 and frameSkipOFF. All3001 selected CPU/tick/work ledger rows,
persistent guest bytes and four selected both-LCD captures matched exactly.
The original installed app data was unchanged; both native children exit0,
reaped, unforced, no surviving owned groups.

ON made **1645284 projected decisions**, all independently checked against the
original FULL comparison, **zero disagreements**. The witness reported
19483943810 requested compared bytes and2210342014 skipped zero-complement
bytes. This is only **10.1886%** of those comparison spans; most bytes are live
payload and still require validation. These lengths are not measured memory
bandwidth: memcmp may stop early on inequality. GPU upload/hit/miss semantics
are unchanged; no reduction in necessary uploads is claimed.

A separate six-case quiet bracket passed all state/work/persistent-data,
selected-screen and process-cleanup gates, with witness/full oracle/Metal API
validation instrumentation OFF. Same-renderer captures were exact; existing
cross-renderer precision differences are reported, not called pixel perfect.

| Case | Process CPU ms/ref | Owner CPU ms/ref | Mean elapsed ms | p99 ms | Worst ms / refresh |
|---|---:|---:|---:|---:|---:|
|G1|18.08819|9.60849|17.13720|32.47433|45.43796 / 2605|
|O1|18.94307|14.12757|17.18862|19.29067|19.59083 / 2756|
|V1|19.16931|14.34413|17.28515|19.41737|22.03129 / 2743|
|V2|19.20652|14.35608|17.18949|19.25371|19.45329 / 2767|
|O2|20.41471|15.03516|18.07971|23.01300|28.49312 / 2468|
|G2|16.73634|9.22072|16.60618|17.15275|17.38563 / 2526|

ROI2400–2800. OFF process CPU18.94307/20.41471, ON19.16931/19.20652ms/ref.
Both ON repeats did not beat the faster OFF control. The closest margin was
negative0.26345ms against OFF drift1.471635ms. Native wall/lifetime CPU provided
no beyond-drift support; the whole-replay slowest120-refresh guard also failed.
No cherry-picking the slower OFF or presenting the average as a proved win.
Metal remains behind the OpenGL controls in this measurement.

## Did the CPU saving just become a wait?

Complete policy windows inside the ROI covered360 of400 refreshes in each Metal
case. Existing CSV wait fields are already means over120 accepted samples,
not cumulative totals. These scopes exclude unrecorded leading/trailing samples,
final drain and other driver/GPU waits; they are not added to CPU or elapsed time.

| Case | Queue capacity wait ms/sample | Upload-arena wait ms/sample |
|---|---:|---:|
|O1|0.00000000|0.00294433|
|V1|0.00000000|0.00208667|
|V2|0.00000000|0.00157600|
|O2|0.00000000|0.03959600|

The observed queue/arena waits did not rise on ON. This does **not** establish a
CPU saving: total process and owner CPU did not reliably improve in the first
place. The new path still assembles current guest bytes, then compares their live
payload at upload. Immutable image/control-block/coverage metadata is constructed
per capture. That source-level extra work is a candidate explanation, not a
measured exclusive allocation cost. No attributable GPU utilization or shader
stage conclusion follows from this bracket.

## Next source target, not implemented or performance-tested

Combine authoritative capture and upload validation instead of adding another
immutable wrapper around already captured bytes. A candidate cache image must
strongly own its GPU resource AND immutable CPU shadow, with exact device,
format, dimensions, stride, coverage, generation and lane metadata. Existing
`GuestRamView` borrowing may compare ownerless current RAM directly; pending or
GPU-owned aliases must retain the original ordered read/export and error checks.
All current guest reads and their order remain mandatory.

On a complete hit, mint a closed validation result for that exact cache image,
so UploadDraw can consume the retained texture without another full comparison
or CPU staging copy. On a partial miss, own the first changed view before any
callback; previously checked chunks can come from the immutable shadow because
they already matched at the original read point. Read remaining ranges exactly
once in original order. A failed later read must not publish a hit. Never use a
bare address, dirty-page bit or revision to bypass byte validity. Cached-node
pointers cannot survive reentrant callbacks or eviction without strong ownership.
The current zero-padding certificate alone does not prove this larger route.

## Post-test lifetime review

The existing deferred-draw constructor clears its CPU spans after UploadDraw
has copied them into immutable GPU ranges. It also needs to drop the newly added
CPU image lease there; otherwise deferred paths can retain unnecessary CPU data.
The one-line reset is source-reviewed after the tested bracket and is built
separately. It is not a new measured speed result, nor a deferred-gameplay proof.
The measured normal profile denies deferred batching via uniform reuse; do not
claim the post-test source is the exact b26d62cf benchmark binary. Actual proof
products are retained before this follow-up build. The experimental flag remains
OFF and this branch is not promoted to main.

All failed setup receipts, exact source/binary hashes, full environments, inputs,
raw ledgers, screenshots, persistent-data checks, wait4/host records and complete
controls remain under `outputs/cara-m1-validated-vertex-image-20261209`.
No user app, renderer default or installed settings were changed. Public summary
contains no ROM, save archive or original-user-data inventory.
