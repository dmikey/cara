# Owner-chain metadata: source-only draft

This default-off Android Atlas diagnostic is **unbuilt and untested**. The
installed private APK still comes from `5521aebeb062a6fd150321f8220fca86486dd184`;
this checkout must not be described as that APK. No renderer optimization,
GL query, fence, phase clock, new lookup/validity scan or policy is added.

Current captures proved an actual metadata gap: five display requests share
ambiguous tiled/linear same-base views, and all 332 sampled program fields are
zero under a path that can legitimately use separable pipelines. Existing
hooks cannot identify the full lit-producer → unlit texture-consumer → resolved
transfer chain. The source adds copied metadata at existing decisions only.

Private admission requires fresh/direct/Fine mode, replay slot 1, and existing
layout/origin tracing. The buffer arms only after successful load/rebind to
avoid treating a legitimate restored frame epoch as backward observation.
Recording covers only frame 120. Owner PID/TID is checked before live snapshots.
Unexpected threads can set only an atomic admission failure, not owner POD.
Seal exchanges admission to closed: delayed foreign CAS cannot mutate published
records. No `GetHandle` is called by diagnostics; it could compile deferred code.
Stage keys and source digests are plain managed metadata, not proof of full
compiled GLSL identity. A changed-value snapshot revision is not GL object lifetime.

The process-lifetime `constinit` POD has 8,192 rows × 96 U64 slots. Disabled mode
never touches its row array. A conservative numeric JSON bound is below 18 MiB.
It retains no Surface/shader/renderer pointers or references. Owner closes and
exports outside hooks after RunLoop and before CoreShutdown/NativeThread return;
host readers pull only after actual return. Early unwinds seal incomplete. Export
failure is diagnostic failure and does not throw into guest teardown. Rearm is
refused, and output creation is exclusive.

## Scalar protocol, schema 1

Rows have one-based `seq`, `frame`, numeric `kind`, and U64 `values`. `Unknown`
is U64_MAX, never a zero-cost value. Signed rectangles have a leading signedness
flag and four zigzag-encoded signed coordinates; unsigned rectangles use flag 0
and raw coordinates. Order is left, bottom, right, top.

A Surface snapshot has 19 scalars: present, process-local creation ID, GL texture,
guest begin/end/size, width/height/stride/scale, format/type/tiled/registered,
historical owner origin/entry/begin/end, and owner-range-nonempty. A null selected
Surface has present=0 and 18 Unknown fields. Nonempty historical owner range proves neither
freshness nor current validity. No validity scan is performed. Same guest base,
different creation ID/layout remains separate.

Binding snapshot carries an explicit selected-handle availability mask (VS/GS/FS bits 0/1/2), followed by 12 scalars: delivery (1 separable/0 other), monolithic
program, pipeline, selected VS/GS/FS handles, VS/GS/FS stage cache keys, VS/GS/FS
managed source digests (zero may mean unavailable). Unavailable selected handles are explicitly Unknown, distinct from a known absent stage handle zero; no
future/neighbor link event is used to infer them. Cross-event GL object lifetimes
are explicitly unknown, even if all names and keys compare equal.

| Kind | Values |
| --- | --- |
| 1 Prepare | preparation ID, accelerated, color/depth-required and shadow flags, color Surface, depth Surface, actual surface rectangle, viewport rectangle |
| 2 Texture request | preparation, unit, 0, enabled, guest address, width, height, format, type |
| 2 Texture resolved | preparation, unit, 1, actual binding, selected Surface, feedback-binding flag |
| 3 Binding | changed-value snapshot revision, handle availability mask, 12 binding scalars |
| 4 Draw | draw ordinal, preparation, primitive, count, mono/pipeline, VS entry, lit/fog, list/IRQ counts, snapshot revision, matching-current-selection flag, handle availability mask, 12 binding scalars (Unknown on mismatch), cross-event-lifetime-known=0 |
| 5 TransferBegin | request, source/destination, input width/height, output width/height, raw flags, input/output formats, scaling, flip, input-linear, dont-swizzle |
| 6 TransferResolved | request, selected source Surface and post-flip rectangle, selected destination Surface and rectangle |
| 7 TransferEnd | request, success, reason (0 success/1 source miss/2 destination miss/3 blit declined/Unknown exception) |
| 8 Invalidate | guest address, size, original caller/origin, selected existing owner Surface after the existing historical publication update |
| 9 Unsupported | preparation, reason, detail |

Unsupported reasons identify software/shadow outputs, feedback/cube/shadow/null
inputs, feedback vertex delivery, binding overrides, declined transfers/CPU fallback and unavailable selected handles. Enabled texture requests
must have matching ordinary resolutions. Unsupported, foreign, overflow,
backward epoch, malformed row, unmatched/declined transfer or incomplete exit
prevents `complete=1`. This remains metadata coverage, not GPU completion,
exact first consumer, full shader-source or byte-validity/lifetime proof.

The invalidation hook observes only the existing post-early-return path;
early returns, pre-window/absent historical ownership, null-owner snapshots and
unobserved helper writers remain unknown. Special inputs are not silently treated as disabled ordinary textures.
No guest draw/copy/transfer is omitted, merged or reordered by this observer.

## Pending validation

The standalone synthetic CPU component source has 16 fresh-process cases for
OFF behavior, copied Surface lifetime, signed rectangles, aliases, row/field caps,
foreign/late hooks and a controlled read-before-seal/CAS-after-seal interleaving on the actual admission atomic, selected-vs-overridden/known-zero-vs-unknown bindings, successful-vs-declined transfer closure, incomplete
exit and backward frame order. It has **not been compiled or run**. It cannot
prove JNI, Android producer placement, GPU rendering, pixel parity or speed.
Independent source review precedes any bounded compiler or Android build stage.
A new build identity, compatible private signing audit and genuine normalboot
seed remain mandatory; no state-header bypass is proposed. Actual Fine controls
retain 66 available fields/LCD/ticks/files/remap; later Counts comparisons require
all 69. No performance/default claim follows from this source draft.
