# RG Slide: current matched Gadd GPU-counter diagnostic

One current baseline capture passed on the physical RG Slide's Mali-G57. It used
the same private `5521aebe` binary and genuine Gadd seed as the accepted
[counts-only observer](gadd-counts-observer-physical-20261212.md), with JIT,
100% guest CPU, 1×, sound, frame skip off, canonical backing on and completion
policy reference off. No CPU sampler ran. No rendering optimization changed.

The existing device counter tool ran once for eight seconds at 100 ms after the
actual owner-thread refresh-241 marker. Its device SHA matched the retained
host tool before mutation. Native restore and stop at 721 passed; the native
thread returned, the counter tool exited naturally, all three owned stages were
reaped with empty groups, and the original private root was restored.

All **69 required work fields** matched the accepted Counts control, including
actual GPU/CPU vertex totals and every legacy lit/fog/remap field. Remap metadata,
selected raw LCD captures/ticks and guest files also matched. Both current
120/720 previews were viewed: lit Gadd/Luigi with the legitimate maroon lower
panel. This is selected stationary-scene coverage, not every animation or VRAM.

## Current counter results

The 79 intervals cover 7.898194 summed driver-reported seconds; their whole
request envelope spans 7.900133 seconds. Maximum counter-read latency was
0.440 ms. The following values are **device-wide, including the compositor**:

| Observed quantity | Value |
| --- | ---: |
| External read total | 9,756,499,696 bytes |
| External write total | 11,009,779,536 bytes |
| External read / reported interval second | 1,235.28 MB/s |
| External write / reported interval second | 1,393.96 MB/s |
| GPU-active cycles / reported interval second | 850.14 million |
| Core-active / (4 × GPU-active) | 94.94% |
| Fragment issue-wait / GPU-active | 67.87% |
| Tiler position-shader wait / GPU-active | 46.16% |
| Interval-weighted reported ALU metric | 21.28% |
| Interval-weighted reported read/write stall rates | 3.17% / 7.36% |

These ratios overlap. GPU-active includes stalled work; the values are not wall
utilization, exclusive vertex/fragment/tiler time or proof of memory-bus
saturation. Actual GPU frequency remains unavailable. The ALU and bus-stall
numbers are reported derived metrics, not newly inferred exclusive durations.
Historical R5/D2 rates were not substituted for this run.

## Clock and refresh normalization

The tool provides monotonic return, boot-time, driver interval-begin and monotonic
sample-request clocks. Current native `-v monotonic` owner anchors bracket the
capture in the same epoch. Boot-time has a different offset and is not used for
app alignment. The reader reserves one millisecond on either side of each
quantized native anchor and retains read latency separately.

There is no exact timestamp for every completed refresh. Complete raw reference
IDs establish progress between owner windows, but interpolation would invent a
precision the observer does not have. Enclosing anchors bound progressed
refreshes during the counter envelope to **120–360**. Consequently the only
per-reference estimates are broad bounds: device-wide read **27.10–81.30 MB**
and write **30.58–91.75 MB** per progressed refresh. They are not exact game-only
traffic. Totals and interval rates are the stronger measurements.

The result supports investigating fragment/tiler issue pressure and
preceding-writer → first-transfer-consumer boundaries. It does not identify a
safe redundant copy, prove a particular shader is slow, or justify weakening
ownership, framebuffer/error checks or guest timing. Existing rejected
copy-image, unchecked-blit, FBO-pool and native-geometry routes stay closed.

The existing four-frame copy census has request surfaces and phase clocks but
no preceding-draw writer ledger. It is intentionally forbidden in counts-only
mode. A future Fine diagnostic must declare that instrumentation separately;
it cannot be presented as quiet Counts timing.

[Manual scalar results and proof hashes](gadd-current-gpu-pressure-20261212-summary.json)
are published. Raw counters, source/review/clean receipts and game captures remain
local. No production gain, policy activation, default change or full-speed claim
is made.
