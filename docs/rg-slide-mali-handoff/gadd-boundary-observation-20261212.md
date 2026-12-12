# Gadd: current draw/attachment/display-request observation

Existing hooks on the private `5521aebe` binary produced a useful but incomplete
boundary trace. No renderer optimization was enabled. JIT, fixed 100% guest CPU,
1×, sound and frame skip off were retained, along with accepted reuse,
canonical backing on and completion-policy reference off.

The native case reached refresh 721 and its owner returned in 25.18 seconds,
but **the case failed** its declared 1 MiB post-exit full-PID log command cap.
The added batch logging produced 1,708,592 bytes; that command exited naturally
with code 0 and the immutable output was retained. The collector stayed within
its separate 16 MiB bound. The original private root was restored, the private
frontend closed and all owned groups reaped. No native retry was run and the
failed case was not retroactively passed.

A separate read-only salvage verified exact device/APK/retained after-root
state/config identity, original selected configuration and old seed, and absent
Cara processes. It copied SHA-verified remap/attachment/LCD artifacts and guest
file inventories. A separately bounded audit of the immutable raw PID output
checked GL cleanup and errors without changing the original cap. The strict
**66 available Fine fields**, remap metadata, selected raw LCD/ticks and guest
files matched the accepted Fine control. Both 120/720 previews were viewed and
showed the lit Gadd/Luigi conversation and legitimate maroon lower screen.
Three full-window vertex totals remain unavailable in Fine; no 69-field equality
was fabricated. No device data, app or native process was changed during salvage.

The first boundary reader then failed its prospective positive-program assertion.
All 332 sampled draw exports had positive vertices but `shader_program=0`.
The source explicitly permits this with separable pipeline delivery; the existing
batch State has a pipeline field but does not export pipeline/stage handles.
A separately reviewed, offline-only reader now treats zero as **unknown pipeline,
stages and source**, and limits a preceding candidate to one draw. It passed once;
the first reader failure remains preserved.

## What the current frame actually shows

At sampled refresh 120, ordered owner-thread observations contain 332 draws and
five display-transfer requests. The last observed same-address candidates are
unlit six-vertex draws 165 and 331. They are not proven to be expensive, the last
GPU writers, or the first consumers of earlier lit work.

| Observed request | Source → destination | Output size | Last sampled same-address draw |
| --- | --- | --- | --- |
| 1 | `0x18000000 → 0x18300000` | 256 × 416 | 165 |
| 2 | same | 256 × 416 | 165 |
| 3 | same | 256 × 416 | 331 |
| 4 | same | 128 × 416 | 331 |
| 5 | `0x18300000 → 0x18000000` | 128 × 416 | unknown |

The first two look identical in these exported fields. **They are not proven
redundant.** Flags, input dimensions and actual resolved rectangles are absent.
The source base has two real attachment candidates: tiled 256 × 416 RGBA8 and
linear 128 × 416 RGBA8 views. Same base address therefore does not establish the
selected image, byte ownership or equivalent operation.

The rasterizer attachment trace covers 120–239: **960 calls, five surfaces and
zero observed identical reattachments**. Its calling-thread CPU total is about
0.240 ms per refresh, including instrumentation. This is limited to profiled
rasterizer sites; raw read/draw FBO attachment calls inside blits are not included.
It does not measure GPU pass/store cost. Repeating a same-FBO state cache would
not address the larger unresolved transfer/fragment/tiler backlog.

## Why a narrow additional observer is justified

Current sampled logs cannot join the preceding lit output to the unlit draw's
actual texture input or bind that draw to its active separable shader stages.
The separate texture-copy census at 241–244 cannot fill a frame-120 gap.
HW_GPU's ordinary trace format includes transfer flags and input/output sizes,
but `LOG_TRACE` compiles to void outside `_DEBUG`; changing the current Release
binary's log filter cannot recover it.

The next source-only proposal extends the existing default-off trace with
already-selected input/output surface IDs/views/ranges, actual pipeline/stage
source-key snapshots, complete display-transfer parameters/resolved rectangles,
and observed cache ownership publication order. It adds no GL queries, fences,
GPU work, policy, timing change or speculative omission. Fixed-capacity owner
records must flag overflow, unsupported paths and unknown/partial aliases.
The intended chain is **lit producer → unlit texture consumer → display transfer**,
with uncertainty retained. No build or physical use is released by that proposal.

Any new binary still needs source review, normal fingerprint/signer checks and
a genuine compatible seed. Any actual optimization must return to matched
clock-free Counts controls with all 69 required fields, pixels/ticks/files,
frame tails and complete wait accounting. These observations are not a speedup.

[Manual scalar summary and independent proof hashes](gadd-boundary-observation-20261212-summary.json).
Raw logs, screenshots, inventories, source/review receipts and failed cases remain
local; they are not published with these notes.
