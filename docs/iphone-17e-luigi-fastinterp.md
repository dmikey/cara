# Luigi on iPhone 17e

The private build tests an inline check of the live timer budget at each
FastInterp block boundary at 100% guest clock. It retains the scaled path
for other clock rates and still checks for halts. The four-core clock
test covers positive, exhausted, negative and fractional budgets.

## Same 3,000-refresh warm replay

Use the [recording replay](ios-movie-performance.md) at 1× GLES,
FastInterp, CLK 100%, 100% speed cap, audio on and adaptive frame skip off.
Set CARA_PROFILE_NO_ADAPTIVE_PRESENTATION=1. Use the same shader cache and
remove CARA_HOST_CPU_TIMING, CARA_CPU_CATEGORY_TIMING and CARA_AUDIO_DIAGNOSTICS
for the first three runs. Keep the per-refresh CSV. Run control, candidate,
then candidate with CARA_RECORD_NEXT_GAME=1, movieStacked NO, movieShowFPS YES
and the default iPhone recording rate. Allow about 100 seconds between tests.
Use CARA_TEST_THERMAL_START=1 to sample thermal state before emulation.

| Run | Refreshes/s | First 600 | Last 600 | p50 ms | p99 ms | Worst ms | Slowest 120 mean ms |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Original, off | 43.92 | 59.40 | 40.33 | 23.94 | 33.17 | 67.13 | 29.03 |
| Inline, off | 44.89 | 59.45 | 42.42 | 23.02 | 30.55 | 51.43 | 26.89 |
| Inline, recording | 39.07 | 49.86 | 36.85 | 26.24 | 35.76 | 64.22 | 30.85 |

The worst refresh was 310 in all three runs. All started and ended under
serious thermal pressure. One sequential comparison does not establish
a repeatable gain. The recorder still cost 13% of throughput in this pair.
The 1080p H.264 video contained 2,295 frames in 76.795 s and AAC audio
lasted 76.836 s. The decoded inset showed the file menu and mission details.
It was blank during dialogue, as in the control. Both raw LCDs matched byte
for byte at 2706 and 3000. Each run submitted all 3,000 presentations,
2,257,297 GPU vertex draws and 1,165,427,622 vertices.

## Heavy lab frames

In a separate run with CARA_CPU_CATEGORY_TIMING=1 and CARA_HOST_CPU_TIMING=1,
the final 600 refreshes spent 12.48 ms per refresh in guest execution
including memory, 7.94 ms on GPU commands, 0.66 ms on services and 0.30 ms
on other work and DSP. Earlier control figures were 13.47 and 8.72 ms
for the first two categories. Graphics changed without a renderer edit,
so do not attribute the whole difference to the timer change.

### Driver sampling

With category timing off, enable CARA_PHASE_CPU_TIMING=1 and
CARA_RENDER_BOOKKEEPING_PROFILE=1 separately from gameplay timing.
The same last 600 averaged 716 GPU draws, 248 lit draws, 343 stream maps
and about 7.71 MB of reused vertex uploads per refresh. Elapsed draw
submission averaged 4.243 ms. Across 6,716 sampled calls the submitting
thread used 31.33 ms CPU in 43.55 ms elapsed (72%). The difference includes
timer overhead and descheduling. It cannot be attributed to GPU stalls
without device counters. Stream mapping took 0.516 ms elapsed per refresh.
Its 3,220 samples measured 1.01 ms CPU over 7.85 ms elapsed. Neither
sample set reported clock failures. Other elapsed spans included vertex
reuse checks 1.171 ms, vertex prep 1.085 ms, framebuffer acquisition
0.722 ms and shader compilation 0.002 ms. Do not sum nested spans.

For a next experiment count adjacent compatible draws by pipeline, bound
textures, uniforms, draw mode and attachments. Measure driver time across
the whole refresh including presentation. Preserve triangle reference
selection, draw order and buffer lifetime. Avoid a larger cache without
evidence of misses. These numbers cover one warm game and do not measure
GPU saturation or confirm an improvement on other titles.

## GLES draw pair and validated index experiment

Base 49e6fbab, private 17e build B with the inline timer in both arms.
Use the replay above. Control leaves both environment flags unset.
Candidate sets CARA_REPEAT_INSTANCES=1 and CARA_VERTEX_INDEX_IDENTITY_REUSE=1.
Use the same warm cache, no phase sampling in gameplay, and check counts
in every 120-refresh window. Measure 3000 refreshes from boot. Rates below
are emulated refreshes per wall second, distinct from the 30 fps movie.

| Run | Refreshes/s | First 600 | Last 600 | p50 ms | p99 ms | Worst ms | Slowest 120 mean ms |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| FastInterp only, off | 43.94 | 52.37 | 42.64 | 23.23 | 30.77 | 62.00 | 27.59 |
| Index reuse + pair scan, off | 44.93 | 53.70 | 43.62 | 22.58 | 29.80 | 54.95 | 26.29 |
| FastInterp only, recording, hot start | 39.27 | 50.30 | 37.90 | 26.03 | 35.31 | 76.98 | 31.64 |
| Index reuse + pair scan, recording, cool start | 47.47 | 59.33 | 36.70 | 18.87 | 34.49 | 71.21 | 31.54 |

Both unrecorded B tests sampled serious thermal pressure throughout.
The two recording tests have different thermal histories. Do not credit
the 8.20 refresh/s spread to the patch. The cool recording reached serious
pressure by the lab, where submission took 4.46 ms vs 4.25 ms in control.
Both recordings decoded as 1080p H.264 with AAC. The candidate showed
active lower-screen menus and the same solid panel during dialogue.
Both raw panels matched the retained control at 2706 and 3000 in all B
runs. These checks cover sampled frames only.

Without recording, the mean fell from 22.76 to 22.26 ms. Vertex checks
fell from 0.805 to 0.627 ms and submission from 3.514 to 3.419 ms.
Presentation rose from 1.221 to 1.404 ms, concentrated in the capped
opening. In the final 600, total time fell from 23.453 to 22.925 ms,
submission from 3.748 to 3.657 and reuse checks from 0.923 to 0.710.
Small increases in map (0.507 to 0.524), uniform (0.780 to 0.792)
and present (0.253 to 0.262) did not erase the elapsed gain.
A separate instrumented comparison showed 27.53 vs 27.36 ms submitting
thread CPU in 38.68 vs 38.12 ms wall across 6,716 sampled lab calls.
This does not establish a GPU completion gain.

The existing index identity check avoided 2,094,103 redundant checks
of 2,689,031,424 bytes per run. It still validates live guest data.
A different owner, generation or extent cannot authorize stale reuse.
B saw 10,657 prospective pairs but issued zero combined draws. Keep the
experiment opt-in and avoid counting prospective matches as saved calls.

### Why the draw pairs did not help

Build C counted 10,657 shadow candidates and exactly 10,657 early
shadow returns before GLES submission. It also counted 1,110,081
changed register rejections, 574,355 changed vertex uniform rejections
and 227,023 grouped or out-of-bounds packet rejections. Scalar packets
with the group bit set have no subsequent registers and were allowed
in C. No eligible pair reached the driver. This is not evidence for
relaxing alias checks or dropping shadow work on other backends.

Recording with counters and both flags yielded 40.25 refreshes/s,
p99 37.36 ms and 34.89 refreshes/s in the last 600. Thermal samples
went from serious to fair and back to serious. With only the index
flag enabled the recording stayed at serious and yielded 36.74/s,
p99 36.90 ms and 33.61/s in the last 600. Reuse checks fell to 0.905 ms
vs 1.009 ms in B's recording control, but submission rose from 3.987 to
4.284 ms, map from 0.545 to 0.575 ms and total from 25.46 to 27.22 ms.
The sustained recording result fails the performance gate. Sampling the
same thermal category does not guarantee matched clocks or power limits.

C with only index reuse and recording off stayed at serious, 39.75/s
overall, p99 35.21 ms, worst 58.02 ms at 652 and 37.94/s in the lab.
Recording cost 2.06 ms per refresh overall and 3.40 ms in the lab
in this sequential pair. Lab submission rose by 0.54 ms, presentation
by 0.09 ms and map decreased by 0.014 ms. These spans alone cannot
explain the difference. All C tests matched both raw LCDs at 2706 and
3000 and the original GPU draw and vertex counts. No public default
changed. Next isolate capture readback, composition and encoder queue
depth under matched thermal conditions before changing batching.

## Recording isolation and exact reuse (private candidate)

Enable CARA_PROFILE_MOVIE=1 for the control and candidate. Read
Documents/cara/movie-profile.json after recording finishes. Each tuple
is count, total ns and max ns. Capture includes polling outstanding
fences. Retire measures each poll and enqueue. Backlog measures queue
delay from enqueue. Compare checks the source, setup covers writer
startup and allocation before composition, compose includes render, and
writer measures from composition return through append and release.
Repeat times the retained-output handoff separately. Finalize includes
draining outstanding work and saving the file. These are elapsed spans
on different threads. Append alone cannot measure asynchronous hardware
encoding. Check the whole refresh, MP4 timestamps, audio and finalization.

CARA_MOVIE_EXACT_REUSE=1 enables comparison on the serial writer after
the capture fence. At native resolution retain one immutable encoder
buffer and a 768,000-byte private copy of the two LCDs. Invalidate on
different pixels, stats, unsupported layout or failed mapping. The
output is never written after append. Do not retain a capture slot.
The comparison can add bandwidth on motion-heavy scenes.

M1 bench only, no guest or phone. The shared Apple writer received
100 scheduled frames at 30 Hz with a simplified 1080p PiP composition
from a saved Luigi frame. Alternate changes to upper and lower LCD rows,
leaving every third input unchanged. Discard 10 startup samples. In
control / reuse / reuse / control order, mean writer job time including
comparison was 1.869 / 1.263 / 1.226 / 1.407 ms. Render calls were
90 / 60 / 60 / 90. Mean post-render time per scheduled frame rose
from 0.073 / 0.056 ms to 0.109 / 0.105 ms (including repeat handoffs).
Finalization took 11.37 / 8.84 / 8.67 / 11.89 ms. Both 100-frame files
had identical decoded frame hashes and timestamps. A changed stats
string and a changed final LCD byte each forced a miss. No live GLES
capture or sound in this bench. On M1, forcing 8-bit CI working format
and requesting Metal-compatible encoder surfaces did not consistently
help across order reversals. Neither is enabled.

The 17e on/off replay, actual repeat frequency, audio sync, queue delay
and sustained performance remain unverified for this candidate.

### Physical 17e results, private D build

The preceding pending verification is superseded here. Same executable
(7c98a664d69361392504b9043911f7966e4eea0bdbfc54cfd1f6074d26f4bba1),
warm cache, 1x FastInterp GLES, fixed 100% guest CPU and cap, adaptive
presentation off, 3000 presentations. Inline budget check on, experimental
draw pairing and index identity off. Recorded 1080p PiP with FPS and audio.
The first four runs used 65 s idle intervals after validation. Lab is
the last 600 refreshes. Thermal state is sampled, not a clock measurement.

| In run order | Thermal start/end | Refreshes/s | Lab/s | Mean ms | Lab ms | p99 ms | Lab p99 ms |
|---|---|---:|---:|---:|---:|---:|---:|
| Reuse | Nominal/serious | 46.83 | 35.99 | 21.35 | 27.79 | 34.65 | 35.74 |
| Off | Serious/serious | 43.59 | 42.68 | 22.94 | 23.43 | 32.58 | 28.63 |
| Standard | Serious/fair | 38.84 | 37.27 | 25.74 | 26.83 | 36.00 | 34.58 |
| Reuse | Fair/serious | 46.55 | 36.12 | 21.48 | 27.69 | 35.51 | 36.42 |
| Reuse, immediate repeat | Serious/serious | 38.14 | 36.49 | 26.22 | 27.41 | 36.20 | 35.02 |

All five runs matched per-window guest draw counts, 2,257,297 hardware
draws and 1,165,427,622 vertices, without software vertex draws. The two
LCD buffers matched the retained control byte for byte at 2706 and 3000.
Decoded samples showed active inset menus and the expected blank panel
during dialogue. Video samples in order were 1918, 2310, 1928 and 2349,
matching the composition plus reuse counts. H.264 1080p with AAC,
29.85–29.95 video fps, monotonic presentation timestamps starting at
zero. Audio durations exceeded video by 4–61 ms. This is not a test of
perceptual sync across the full file.

Standard vs immediate repeat, in ms. Capture per guest refresh 0.023 /
0.021. Per video frame, queue delay 0.031 / 0.018, estimated writer job
4.433 / 4.304 including comparison 0 / 0.125, weighted composition
4.087 / 3.857, setup 0.052 / 0.040 and combined handoff 0.294 / 0.282.
Finalization 5.74 / 21.74 once. Only 101 pictures reused in each trial.
The hot repeat spared 4.3% of compositions. No sustained win. Leave off.

Lab elapsed ms per refresh for off / standard / hot reuse. Draw 7.913 /
9.188 / 9.372, including submit 3.738 / 4.330 / 4.395. Presentation
0.259 / 0.330 / 0.378. Stream mapping 0.514 / 0.519 / 0.542.
Standard recording costs 3.40 ms in the lab vs off. A faster writer
did not improve that gap. Temperature and clock changes complicate
causal attribution. Profile GPU composition alongside game draws next.

## Single-pass recording compositor, private 17e

Build G (8abb37e11291cb86c1f652222cc2f381bcb8407730a36e958fbdef5f03c9b054)
passed the no-JIT audit. Keep the same warm game, 3000 refreshes,
1x FastInterp GLES, 100% guest CLK and cap, no frame skipping and no
index, pair or repeat experiments. Enable CARA_PROFILE_MOVIE=1,
CARA_HOST_CPU_TIMING=1 and CARA_TEST_THERMAL_START=1. For the two
recordings set CARA_RECORD_NEXT_GAME=1, movieStacked NO, movieShowFPS
YES, iPhone default 30 Hz. Only the second enables CARA_MOVIE_GPU=1.
Leave 35 seconds between validated runs. All three matched the same
120-refresh draw windows, 3000 presentations and both raw LCDs at
2706 and 3000. Check the compositor on Mac from the repository root with

```sh
xcrun --sdk macosx clang++ -std=c++20 -O2 -fobjc-arc -framework Metal -framework CoreGraphics -framework Foundation -framework CoreVideo tests/ios_movie_compositor_test.mm -o /tmp/cara-movie-test && /tmp/cara-movie-test
```

| Run order | Hz | Mean ms | p99 ms | Worst ms | Process CPU ms/refresh | Emulation CPU ms/refresh | Final 600 mean ms |
|---|---:|---:|---:|---:|---:|---:|---:|
| Core Image | 38.49 | 25.98 | 36.18 | 73.68 | 26.64 | 22.33 | 27.22 |
| Metal composition | 39.32 | 25.43 | 35.88 | 63.02 | 24.81 | 21.84 | 26.85 |
| Recording off | 45.54 | 21.96 | 35.13 | 50.03 | 20.59 | 18.67 | 25.69 |

All worst intervals were at 310. Both recordings sampled serious thermal
pressure throughout. Off started serious, improved to fair, then returned
to serious, so the overall delta includes different thermal conditions.
All battery samples were 80%, charging with Low Power Mode disabled.
No energy or runtime claim. Process CPU sums threads and may exceed wall.
The separate F run at all-serious samples measured 24.68 ms GPU recording
vs 22.54 ms off, final 600 at 27.02 vs 23.29 ms.

Per encoded frame in G, composition fell from 4.541 to 1.566 ms including
1.463 ms waiting for GPU completion on the serial movie queue. Writer
handoff increased from 0.300 to 0.370 ms. Total measured writer work
fell from 4.888 to 1.982 ms. Queue delay 0.018 to 0.020 ms, capture
0.022 to 0.021 ms per refresh, finalization 23.06 to 18.36 ms once.
Presentation rose 0.890 to 1.255 ms overall, concentrated in the opening
600 (2.968 to 4.842 ms). Even there, whole refresh improved from 20.131
to 19.776 ms. Lab presentation stayed at 0.33 ms. Lab submission rose
4.352 to 4.403 ms and remains above off at 4.079 ms. These spans overlap.

All 2278 GPU frames completed in a single pass without Core Image fallback.
Compared with the 2326-frame control, 29.85 vs 29.84 encoded fps,
longest interval 68.3 vs 73.3 ms, monotonic PTS starting at zero, AAC
duration within 34 vs 42 ms. Inspected decoded PiP menus, HUD and dialogue.
First synchronous build E had a 362 ms preparation spike and a 262 ms
movie interval. F and G build asynchronously, using Core Image until ready.
Their pipeline preparations took 4.13 and 5.23 ms on a warmed driver.
Cold startup with the async change remains unverified. Keep private until
cold startup, other devices and unplugged energy costs are measured.

## 17e unplugged draw and recording comparison, private H

Luigi USA, normal boot to Gadd, 3,000 refreshes, learned caches, 1× GLES,
FastInterp, fixed guest 100%, cap 100%, adaptive clock and frame skip off.
Same binary for four wireless runs. Use air17.py in the private phone-movie
directory with the run labels below. Enable CARA_HOST_CPU_TIMING=1 and
CARA_PROFILE_MOVIE=1 throughout. DirectOrder adds CARA_GPU_VERTEX_REUSE=1
and CARA_DIRECT_ORDER_REUSE=1. GPU adds CARA_MOVIE_GPU=1 for the Metal
1080p PiP recorder with HUD. The game still uses GLES.

In a separate lab probe, submission occupied 5.028 of 10.929 ms in draw
handling. Across 6,716 sampled submissions CPU time was 37.036 ms over
51.745 ms elapsed. Of 716 draws per refresh, 468 were unlit. Direct indexed
delivery for these draws bypassed the old pool search. Look ahead up to
four unused compatible slots and move the complete matching entry with its
index buffer. Require exact input bytes and index shadow. Keep draw order,
lit correction and validation. Sanitized reuse test passed 32,343 cases.

Wired warm direct-only to DirectOrder reduced lab vertex uploads from
357.93 to 324.67 kB/refresh, still above stock 272.40. Reuse checks grew
from 0.660 to 0.764 ms. Lab mean moved from 22.941 to 22.829 ms, with
no clear full-run gain. Maps and remaps stayed at 1,121,271 and 622,657
bytes per lab refresh. These are overlapping logical counts. Hardware
DRAM throughput and saturation were unavailable. The first direct probe
hit 1,585 ms at refresh 310. Compilation occurred in the same window but
does not explain the full stall. Keep experimental.

Times in ms per refresh. Submission is included in draw time.

| Wireless run in order | Mean | p99 | Worst | Process CPU | Draw | Submit | Present | Last 600 mean |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| offAirBaseH |22.672|30.669|51.369|21.399|7.447|3.490|1.027|23.282|
| offAirDirectOrderH |19.642|28.485|61.463|18.188|5.946|2.701|1.192|23.359|
| hudDefaultGPUAirDirectOrderH |24.362|34.202|75.461|23.682|7.830|3.539|1.140|25.178|
| hudDefaultGPUAirBaseH |25.281|36.104|72.016|24.696|8.545|3.985|1.072|26.334|

Only offAirDirectOrderH began fair. It reached serious by refresh 2340.
All other runs were serious. Compare the final 600 for recording off.
With recording on, the combined experiment saved 1.014 ms process CPU
and 0.919 ms elapsed. Present rose 0.068 ms. Finalization was 18.315 vs
18.209 ms once per movie. Candidate 29.956 fps, maximum interval 76.7 ms
vs 71.7, audio/video duration difference 65.67 vs 40.4 ms. Single trials.
All 3,000 presents, 2,257,297 hardware draws, no CPU fallback. Both LCDs
matched offLong byte for byte at 2706 and 3000. Inspected PiP playback.

Separate Power Profiler runs offPowerAirDirectOrderH and
hudDefaultGPUPowerAirDirectOrderH, unplugged, serious, 55% brightness.
Mean refresh 22.791 vs 24.795 ms, process CPU 21.473 vs 24.136 ms.
SystemPowerUsageLevel duration-weighted after first zero reading was
27.3 vs 26.5 percentage points/hour over about 20 seconds each. Different
scene windows, gauge stayed at 80%. No evidence of a battery improvement.
Next isolate direct draw cost from pool search with interleaved trials
at matched thermal state and measure longer identical power windows.
