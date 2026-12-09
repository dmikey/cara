# M1 Private RGB565 output experiment, 2026-12-09

Status: CLOSED, default OFF. Component and selected gameplay correctness passed; performance adoption failed. Do not repeat this bracket or promote the flag.
Based on main 7aea713e. This is a distinct experiment from the closed draw/display
composite and buffer pools. Those routes remain off.

The retained direct AllocateBytes scope was approximately 0.094 ms per refresh.
That scope cannot explain the complete Metal/OpenGL CPU gap: deferred allocation,
mapping and destruction may occur elsewhere. This experiment tests whether a
fresh GPU-only output avoids CPU-visible backing costs. It does not claim that
Private storage must be faster on unified memory.

Only dense, completely written, unscaled RGB565 raw display outputs at 1x are
eligible. CARA_METAL_PRIVATE_RGB565_OUTPUT=1 opts in; otherwise the original
Shared allocator and publication remain unchanged. All buffers retain tracked
hazards and normal reference retention. There is no buffer pool or overwrite.
The original kernel, dispatch, source resolution, command commit, queue tracking,
predecessors, write seals, authority publication, invalidation and write notice
remain intact. CPU reads use the existing MetalSurfaceWriter completion checks,
then the closed Private exporter. No permanent CPU mirror or stale-RAM fallback.

The exporter retains the producer and buffer, checks exact queue/resource/generation,
requires successful completion, copies an aligned enclosing span into fresh Shared
scratch, waits/checks that readback, then copies only the requested bytes.
macOS buffer blit offsets and sizes must be multiples of four:
[Apple buffer blit reference](https://developer.apple.com/documentation/metal/mtlblitcommandencoder/copy%28from%3Asourceoffset%3Ato%3Adestinationoffset%3Asize%3A%29?language=objc).
The enclosing span cannot leave the completely initialized backing.

Actual Apple M1 component test: nine positive checks and seventeen rejection
checks passed with Metal API validation enabled. Includes exact partial/unaligned
reads, retained backing, queue/resource/generation/range rejection and a real
pending producer. One compile (1.599 s), one test (0.530 s), both exit 0/reaped;
seven proper-host both-installed-app quiet checks, cleanup empty. This proves the
helper behavior, not full writer failure injection, gameplay or a speed gain.
Receipts: workspace outputs/cara-m1-private-byte-output-20261209/component-attempt-1.

CARA_METAL_PRIVATE_RGB565_WITNESS=1 adds diagnostic incidence counts only:
eligible/selected outputs, selected bytes, actual exporter calls/bytes/failures.
No clocks, GPU queries or extra GPU work. Disable witness for performance runs.

Required next gates: exact-source private JIT build; same-binary OFF/ON normal-boot
Luigi correctness with nonzero admission and both LCDs/guest ticks/full workload
and user-data parity; then a reviewed OpenGL-bracketed CPU/tail comparison at
100% guest CPU, frame skip off, sound and pacing on. Reject a result explained by
OFF drift, increased readback/wait costs or regressions. No public/default change.


## Actual integration and closed performance bracket

Tested engine revision **b18025c65fdadd8f8bfa9d4d1cfc5ceca625ec4b**.
Full Metal build308.967s and matching OpenGL build8.775s, exit0/reaped, no
cleanup, 523/16 proper-host quiet checks. Existing pinned compiler sources were
used; installed apps and their data were not changed.

One diagnostic OFF/ON correctness pair passed. Both used5798 eligible outputs;
ON selected all5798,890572800 requested output bytes. These are cumulative
allocation/output bytes, not measured bandwidth or live resident memory.
No selected-output CPU export was requested in this replay (the witness was
active). This does not prove that saves or other scenes never require readback.
All3001 selected ledger rows (ticks, global ticks, four PCs and required work),
persistent guest files and all four selected both-LCD captures matched exactly.
The OFF captures also matched the retained Metal reference at800/1600/2400/3000.
No omitted draws or software vertex fallback. Both native children exit0/reaped,
unforced/empty owned sessions. Original installed user data unchanged.

A separate six-case OpenGL/MetalOFF/ON/ON/OFF/OpenGL bracket used the same built
source, JIT100%,1x,sound,pacing100%,frameSkipOFF. Local caches were fresh per
case; private driver warmth is unknown. Runtime validation/witness instrumentation
was off. Every case passed selected-state/work/files/screens and native cleanup.
Cross-backend pixels retain the existing precision differences; only repeated
same-renderer and OFF/ON pixels are asserted exact. This is normal boot through
the title/intro/Gadd lab, not full Gate traversal or all-frame/whole-VRAM proof.

| Case | Process CPU ms/ref | Owner CPU ms/ref | Elapsed mean ms | p99 ms | Worst ms / refresh |
|---|---:|---:|---:|---:|---:|
| G1 | 19.04828 | 9.98633 | 18.08762 | 38.24317 | 215.13675 / 2667 |
| O1 | 22.45182 | 16.41123 | 19.40417 | 28.19037 | 40.18863 / 2799 |
| P1 | 19.84333 | 14.73997 | 17.68126 | 21.70050 | 22.27263 / 2758 |
| P2 | 22.83600 | 16.52255 | 19.19234 | 24.43304 | 174.50412 / 2556 |
| O2 | 22.98725 | 16.55735 | 18.67242 | 24.34621 | 25.64442 / 2729 |
| G2 | 22.29343 | 11.08043 | 19.97798 | 59.02283 | 176.55288 / 2448 |

ROI2400–2800. OFF process CPU22.45182/22.987245, ON19.8433325/22.836ms/ref.
The closest margin is **negative0.38418ms**, versus OFF drift0.535425ms; both
ON runs did not beat both controls. There was no beyond-drift native-wall or
lifetime-CPU support. Main-window and whole-window worst-frame guards failed.
Keep OFF: the first ON result alone is insufficient, and the174.504ms P2 spike
must remain in the report. At that refresh2556, owner CPU15.511ms and process
CPU24.605ms do not account for174.504ms elapsed. That observation does not
separate GPU blocking from scheduler or other host delay.

Host-entry snapshots showed variable FileProvider, WebKit, WindowServer and
other activity, but those coarse snapshots cannot establish the cause of a
particular hitch. No user/system services were stopped and no run was discarded
or repeated. Do not compare these numbers directly to older quieter runs and
call the difference an engine regression.

## Separate CPU phase attribution

One additional diagnostic with the Private output flagOFF used the existing
FRAME_COST/EARLY_PROFILE counters and200-refresh captures. It matched quiet O1
in all ledger state/work, persistent files and selected both-LCD captures.
Instrumentation adds clocks, captures and some incidence cache lookups; these
elapsed host scopes are **not exclusive CPU time** and cannot be compared directly
to quiet timings. Parent and child scopes overlap: do not add them.

| Scope | Instrumented elapsed ms/ref | Relationship |
|---|---:|---|
| Bind/preparation |3.99132|Parent of vertex inputs, attachments and sampling|
| Vertex inputs |1.28699|Inside preparation|
| Record |3.53561|Parent of append/encoding|
| Draw upload |1.34886|Inside encoding/record|
| Vertex-cache byte comparison |0.66019|Inside upload cache lookup|
| Transfer host |3.13107|Includes nested resolve/publication work|
| Presentation |1.86368|Includes preparation and submission|
| Submission-capacity wait |0.00179|Observed existing queue wait scope|
| Upload-arena wait |0.02313|Observed arena reuse wait scope|

The upload cache handled1384.79 hits and5.98 misses/ref. It compared12.276MB/ref
across1400.84 comparisons, while hashing only29.53KB/ref (0.00328ms). Existing
recent/ordinal hints are already enabled by `common/apple_metal_policy.h`;
enabling them again would not address this cost. This makes a **typed immutable
vertex-image identity across preparation and GPU upload** the next source-design
target. It must retain owner/generation/device/layout and lifetime proofs through
guest writes, aliases, invalidation and failures. A raw pointer or unchecked
revision is insufficient. No such bypass is implemented or approved by this result.

Existing capture reporting also emitted retired-command GPU timestamps. The
initial diagnostic scope incorrectly said no GPU timestamps; the retained
PHASE-PROFILE-SCOPE-CLARIFICATION.json corrects this without changing the attempt.
There were119349 retained records,3 missing timestamps,0 dropped. For commands
submitted in the ROI,17137 records summed to31.046ms/ref but their interval union
was17.171ms/ref. Neither is full-device GPU utilization; overlapping command
intervals are not exclusive vertex, fragment or tiling time. Missing timestamps
remain unknown. The summed31ms must not be added to CPU or frame time.

All actual stages are closed; there are no owned jobs left. No public app,
renderer default or installed profile changed. This experiment is retained on
its research branch, not enabled on main.

Receipts and raw ledgers are under the workspace output root
`outputs/cara-m1-private-byte-output-20261209`: component-attempt-1,
correctness-attempt-1,comparison-attempt-1 andphase-profile-attempt-1. Exact
launch environments, source/binary/resource hashes, input schedule, host
snapshots, wait4 receipts, counters, captures and persistent-data checks remain
there. Public summary evidence contains no ROM, saves or user-data inventory.
