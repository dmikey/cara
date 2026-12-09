# M1 validated vertex-image reuse, 2026-12-09

Status: source staged, CPU component passed; engine/game/performance pending.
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
