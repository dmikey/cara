# M1 single-pass vertex capture and upload validation

Status: component and actual game correctness PASS; quiet CPU/tail gates FAIL. Closed OFF.
Opt-in only: `CARA_METAL_SINGLE_PASS_VERTEX=1`; default OFF.
The preceding zero-padding experiment remains closed OFF and is absent here.

Capture still reads the original indices first, selects the unchanged raw read
plan, evaluates current default attributes, then observes each required current
vertex range in the original order. A previous-frame ordinal selects a candidate,
never proves validity. The candidate strongly owns its immutable CPU shadow and
an optional independent read-only GPU input texture.

When RAM owns an entire range, the existing registered GuestRamView can compare
its current bytes directly. PrepareVertexRead retains the original pending-draw
publication and retirement checks. NativeSegments additionally rejects failed
writers and refuses borrowing any GPU-owned range. Missing/unavailable views
use the original ordered ReadGuest/export. The native reader and view both use
MemorySystem::GetPhysicalRef with exact range bounds; they introduce no guest
clock or MMIO side-effect shortcut. No borrowed view survives another callback.

A complete hit needs no CPU staging vector or second upload-cache comparison.
A changed range is owned before another callback. On a partial miss, copy the
immutable candidate once: its previously checked chunks are the values observed
at those earlier read points. Overwrite the changed chunk and perform every
remaining original read before minting a proof. A failed or missing read cannot
publish a hit. Changes in constant values/coverage/extent use the original full
capture assembly. Strong values survive eviction and reentrant frame changes;
stale cache tickets cannot publish into the new frame.

The value proof retains its CPU image without a per-hit heap allocation. Copy2D
checks exact CPU owner, format, dimensions and stride. Only the independent
immutable texture-cache branch can attach a persistent GPU lease; arena-page
fallbacks cannot. Retained command ownership and the original device/shape,
tracked-hazard and error checks remain. GPU textures retain their buffers through
Metal's normal command retention; CPU proofs are dropped after UploadDraw has
created immutable GPU ranges in deferred batches. No shader, triangle order,
quaternion correction, GPU vertex work, draw or transfer is skipped.

The CPU candidate cache is bounded to1024 slots and24MiB of logical CPU plus
possible GPU backing, conservatively charging twice the image bytes plus metadata.
The pre-existing GPU cache remains separate. These logical budgets exclude
physical allocator rounding and resources retained by active readers; they are
not a hard aggregate GPU/RSS ceiling. A cache miss may still allocate/copy; no
OOM transparency or across-title speed claim is made.

`CARA_METAL_VERIFY_CAPTURE=1` builds the complete legacy image independently
from the SAME current observations, without rereading guest ranges, and checks
all hit/miss output bytes. Borrowed equal bytes are copied only for this oracle.
`CARA_METAL_CAPTURE_WITNESS=1` counts current observation ranges/bytes, capture
hits/misses, fallback/borrow use, payload copies, actual input-texture uploads,
GPU lease hits/binds and failures. OFF/ON must have equal successful read totals.
Disable witness and oracle for quiet performance. Counted byte lengths are not
hardware bandwidth and exclude the oracle's diagnostic copies.

New component gate:18225 ASan/UBSan checks over1200 generated cases, including
partial misses, current read order, missing/failed reads, changed earlier RAM,
reentrant stale tickets, bounded eviction and retained readers. Actual Apple M1
GPU gate: three bit-exact blit readbacks,420 ordinary-cache evictions, wrong CPU
owner/extent guards, and rejection of arena-page persistence on an unretained
command. These are explicitly synthetic component data and a fixture frame
selector, not emulator guest ticks or dummy game draws.

Five additional ASan/UBSan checks passed after hardening moved-from value proofs.
Closed original CPU/GPU fixtures were not repeated; the nonnull algorithms stayed
unchanged. Successful native read counters were then added as diagnostic fields;
engine/game gates must validate the complete current source.

Next: exact-source JIT build, one normal-boot OFF/ON Luigi correctness pair with
current reads and full-image oracle, selected both LCDs/work/ticks/persistent bytes
exact, then one OpenGL/MetalOFF/ON/ON/OFF/OpenGL bracket at guestCPU100/all4timers,
sound,1x,pacing100,frameSkipOFF. Inspect total/owner CPU, native wall/lifetime CPU,
frame tails and existing queue/arena waits together; never hide a shifted wait.

Local receipts: workspace outputs/cara-m1-single-pass-vertex-20261209.

## First actual correctness pair, before timing release

b4055ec0 passed the normal-boot OFF/ON pair. Both observed exactly3114508
successful current ranges and21441703910 bytes. All1535912 completed ON images
matched independent complete assembly;1378079 capture/GPU-lease hits,
157833 misses,1467043 borrowed ranges,0 unavailable-view fallbacks and0 oracle
failures. Payload copy accounting was1173639892 bytes against19037793494
observed vertex bytes (diagnostic oracle copies excluded, not bandwidth).
Selected both screens, every selected ledger/work state and persistent bytes
matched, and original data was unchanged. No quiet timing was released.

The same witness caught a work shift: actual input texture uploads rose from
43435/94568960 bytes to47482/156469248 bytes. A direct lease bypassed the old
cache's LRU and per-format ordinal maintenance as well as its redundant byte
comparison. Correct this cache interaction before judging performance.

## Usage/ordinal accounting correction

A captured GPU lease now retains a small usage stamp, sharing a clock and ordinal
ordering metadata with the original cache. It updates recency and consumes the
same per-format ordinal position as the original lookup. It never holds a raw
cache-node pointer or validity callback. Eviction can detach the stamp safely;
the texture/CPU shadow still have independent strong ownership. Touching detached
metadata does not assert cache membership or byte validity. Original cache ID,
shape and complete-byte checks remain whenever a real lookup is needed. Source
bytes, all current guest reads, GPU command/error work and shaders are unchanged.

New actual M1 GPU test passed with ASan/UBSan and Metal validation:840 churn
allocations,53 direct-lease touches,2 exact readbacks, retained node while touched,
actual eviction after touches stop, and correct next-frame ordinal behavior with
recent hints disabled. CPU builder/cache algorithms were unchanged; their closed
component tests were not repeated. The corrected engine needs its own OFF/ON
current-read/oracle/screens gate before the first quiet timing bracket.

## Corrected source and actual timing result: closed OFF

Measured source `ff574e29d5ded066d84ba888924c38d8fd5b89d9` built cleanly
with JIT enabled. The corrected OFF/ON diagnostic pair passed again with exactly
3114508 current read ranges and21441703910 observed bytes in each process.
All1535912 completed ON images passed the complete assembly oracle;1378079
capture/GPU lease hits,157833 misses,0 oracle failures. All3001 ledger states and
work records, persistent guest bytes, and both LCDs at800/1600/2400/3000 matched
within Metal. Uploads were43435/94568960B OFF and43436/94571008B ON: one extra
2048B allocation remains in the original independent cache's history. This was
counted, not hidden or treated as omitted required work.

One six-process bracket then ran, each case only after the preceding full PASS:
OpenGL, Metal OFF, Metal ON, Metal ON, Metal OFF, OpenGL. All used JIT, guestCLK100,
all four timers, SDL sound,1x,100% pacing and frame skip OFF. Diagnostic oracle,
witness and Metal API validation were disabled for timing. Private local shader
caches started fresh; Apple's private driver cache warmth is unknown. The replay
is normal boot through title/intro/Gadd lab, not a full mansion Gate traversal.

Main window refreshes2401–2800,400 refreshes; milliseconds per refresh:

| Case | Process CPU | Owner CPU | Mean elapsed | p99 | Worst | Slowest120 mean |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| OpenGL G1 |22.454|11.432|20.637|42.014|56.830|22.475|
| Metal O1 |31.723|22.134|38.142|114.178|136.827|57.814|
| Metal S1 |32.101|22.795|27.961|36.472|41.795|28.355|
| Metal S2 |32.201|23.322|30.246|43.911|47.802|31.694|
| Metal O2 |29.793|21.000|29.950|73.526|94.967|36.758|
| OpenGL G2 |24.833|12.307|23.448|74.563|186.417|27.318|

These are overlapping CPU/elapsed scopes, never added. Both ON CPU values were
above both OFF controls; the closest margin was -2.408ms, with1.930ms OFF drift.
Native process launch-to-reap wall seconds were72.880/93.221/78.049/83.547/
80.814/74.448 respectively; process-lifetime CPU seconds68.607/92.836/87.027/
90.772/84.981/70.192. Neither complementary metric supplied a beyond-OFF-drift
activation benefit. Late-window CPU and worst-frame guards and whole-run worst
also failed. Smoother main-window tails alone do not justify activation.

Existing adaptive-queue policy CSVs cover two complete120-sample windows fully
inside the main window,2450–2689 (240 of400 refreshes). Queue-capacity wait /
upload-arena wait means in ms per accepted sample were O1:16.013/0,
S1:0/0.8435, S2:4.9925/0, O2:0/1.4573. These fields already contain per-sample
means; they are not cumulative counters. The policy changes where waits occur.
No extrapolation to the uncovered160 refreshes, final drain, all GPU waits or
hardware utilization is valid. This evidence does not establish total wait
savings and does not rescue the CPU regression. It also does not isolate which
new bookkeeping operation consumed the extra CPU; that needs a separate profile.

Every case exited0, was reaped unforced with its owned group empty, and preserved
original installed apps/data. Every required work vector matched, with0 skipped
and0 software vertex draws. Both selected LCDs were byte-exact within each
renderer. Cross-renderer output retains existing differences: top RGB mean
absolute error0.098–0.303 levels, maxima1–65; bottom exact after800, which differed
in9 channels (max4). Do not claim exact Metal-versus-OpenGL pixel equivalence.

Decision: correctness PASS, performance FAIL, default OFF. Preserve this research
branch, source, failed/rejected receipts and exact tested products. No mainline
or installed-app promotion, repeat bracket, or performance claim. The remaining
Metal CPU gap in this bracket is real enough to reject this implementation,
but its magnitude is scoped to these controls and does not revise older results.
Local `FINAL-GATE.json` binds source, correctness, six-case results and both
analyses in outputs/cara-m1-single-pass-vertex-20261209. The `repro` subfolder
preserves exact orchestration and analysis scripts with SHA256 hashes.

## Follow-up profile and immutable Shared comparison backing

One diagnostic OFF/ON pair of the exact frozenff574e29 binary passed all
state/work/files and selected both-LCD checks. An owned sampler observed each
private native process for8seconds at a requested1ms interval after capture2400;
native and sampler children exited0/reaped without cleanup. FRAME_COST,
EARLY_PROFILE, witness and every200-refresh captures were enabled. These timings
must not be compared directly with quiet controls, nor interpreted as isolated
CPU cycles. Sample counts are observations, not memory latency or cache counters.

For2401–2800, vertex capture elapsed cost was2.425ms OFF versus3.526ms ON;
its guest-read scope1.488 versus2.149ms. Draw upload was2.976 versus1.566ms,
with original upload comparisons1.125 versus0.247ms and requested comparison
span12.276MB versus1.560MB per refresh. Those comparisons moved into current
capture; they did not disappear. The ON sample stack under CaptureMetalRawIndices
included164 samples in SinglePassVertexBuilder::Range,112 in its native compare's
memcmp. No evidence identified cache eviction scanning as the largest overhead.
Queue-pressure waits also differed0.216 versus5.198ms in these diagnostics;
there is no isolated causal attribution from that pair.

A new private option CARA_METAL_CAPTURE_SHARED_SHADOW=1 lets an image compare
against the existing immutable Metal input buffer instead of its separately
allocated CPU shadow. Identical payloads already resolve to the same independent
buffer in the original upload cache, which may improve comparison locality.
This is a hypothesis, not a demonstrated cache-miss reduction. The original CPU
shadow stays retained and remains the exact output proof. Every current guest
range and constant is still checked, with the same publication, ownership and
error rules. Only buffers admitted by the existing device/format/pitch/length,
Shared/Tracked/ShaderRead/noheap guards can supply the view. Strong texture
ownership retains the buffer after command completion or ordinary-cache eviction;
no upload-arena page, borrowed RAM or mutable GPU output is admitted. No wait,
validation or GPU work is removed.

New focused actual M1 ASan/UBSan+Metal-validation component PASS: four probes
covering hit, identical separate capture, changed current data and post-eviction
retention;420 synthetic churn allocations and one exact GPU readback. Original
CPU output addresses remain unchanged. This fixture performs no game draw and
its fixed frame selector is never linked into the emulator. Engine correctness
and quiet performance of this new option remain pending; default OFF.

## Shared-backing engine result: correct, no reliable activation benefit

Measured source `44cd22dddbae428a560b2acfbdaa063765dc494c` built cleanly with JIT.
The OFF/ON pair passed all1535912 independent complete-image checks, with1378079
capture/GPU lease hits,157833 misses and0 failures. Both observed3114508 current
ranges and21441703910 bytes. All3001 ledger states/work records, persistent bytes
and both selected LCDs matched. Upload counts/bytes stayed43435/94568960 OFF versus
43436/94571008 ON; the same extra2048B allocation remains included.

One new six-case bracket, with all diagnostic clocks/oracles/witness disabled,
completed all gates for state/work/screens/files/process cleanup. JIT100,all4timers,
sound,1x,100% pacing,frameSkipOFF. Same normal-boot title/intro/Gadd workload,
not a full Gate traversal. Each local shader cache was fresh; driver warmth unknown.

Main window2401–2800, milliseconds per refresh:

| Case | Process CPU | Owner CPU | Mean | p99 | Worst | Worst refresh | Slowest120 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| G1 | 17.141 | 9.372 | 16.606 | 17.207 | 17.487 | 2633 | 16.678 |
| O1 | 21.923 | 16.078 | 20.599 | 27.700 | 28.822 | 2454 | 20.959 |
| S1 | 20.665 | 15.219 | 19.650 | 24.023 | 24.704 | 2419 | 19.841 |
| S2 | 27.836 | 19.464 | 46.331 | 89.267 | 155.793 | 2556 | 59.192 |
| O2 | 27.755 | 19.693 | 41.657 | 75.662 | 90.182 | 2798 | 50.546 |
| G2 | 23.252 | 11.849 | 22.409 | 66.634 | 98.579 | 2650 | 29.622 |

The first ON saved1.258ms of processCPU against O1. The second did not reproduce
that result. OFF drift was5.832ms; closest primary margin -5.913ms, no complementary
native-wall or lifetime-CPU support beyond drift. Main-window worst-frame guard
failed. OpenGL also drifted17.141→23.252ms of processCPU. These results establish
no reliable benefit, not that the source change alone caused all later slowdown.
Do not subtract quiet timings across this bracket and the previous source bracket.

Existing policy sample coverage varied: O1/S1/S2 each360 accepted samples inside
the400-refresh main window; O2 only240. Per-sample queue-capacity/upload-arena wait
means(ms) were O1:0/0.4362, S1:0/0.3626, S2:0/18.9283, O2:0/14.3589. The
covered guest windows differ; no direct late-run wait subtraction or extrapolation
to the whole window/final drain/all GPU waits is valid. The early saving therefore
does not demonstrate a reliable reduction without moving the wait. CPU scopes,
wall and GPU/queue wait measurements overlap and must not be added.

All six native processes exited0/reaped without forced cleanup or surviving owned
groups. Installed apps/data unchanged. Required work counts match,0 skipped draws,
0 software vertex draws. Both LCDs byte-exact within each renderer at800/1600/2400/
3000. Cross-renderer baseline color differences remain; no exact cross-renderer
pixel claim.

Decision: default OFF, no promotion. This profile-backed comparison-backing change
is committed as research; locality remains a hypothesis and CPU savings unverified.
The large late upload-arena waits remain an unresolved measured target. Do not
repeat this bracket to select a favorable outcome. `SHARED-SHADOW-FINAL-GATE.json`
binds source, component, correctness, profile and timing receipts. Exact scripts
are preserved under `followup-repro`; exact tested products are retained separately.
