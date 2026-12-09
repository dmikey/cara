# M1 single-pass vertex capture and upload validation

Status: new CPU/GPU component gates passed; engine/game/timing pending.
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
