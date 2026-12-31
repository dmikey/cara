# iOS GLES texture setup and frame pacing

The iOS GLES rasterizer now keeps up to 16 idle sampler objects per 2D texture unit. A hit swaps the selected object into the active slot. On a miss at capacity, Cara updates the active object in place. The cache follows rasterizer lifetime. Cube samplers stay independent.

The key describes effective GL state, including the initial GL minification filter, border color and both LOD bounds. Compare against the mutable path by setting CARA_IOS_SAMPLER_REUSE=0 before creating the renderer. The host-side comparison covered 600,000 modeled transitions, including saturation and opt-out. An earlier instrumented M4 prototype counted 663,916 hits and 25 new objects, reducing sampled sampler parameter writes from 776,624 to 150.

The ARM64 iOS GLES decoder expands aligned ETC1 and ETC1A4 rectangles in 4×4 blocks. Other cases retain the scalar path. On the development Mac the extracted decoder matched the scalar reference for 8,960,160 randomized pixels, including partial rectangles with untouched surroundings.

## Dark Moon replay

Use a local US copy with the same initial save. Start from boot, press A at refresh 60 and every 150 refreshes through 2760. Keep CaraInterp, 1×, fixed guest CPU and cap at 100%, audio on, frame skip off. Record 3,000 refreshes with 120-refresh windows. Check guest ticks, core ticks, PC, draw requests, command lists and upper screen swaps across all 25 windows. Compare the 400×240 upper and 320×240 lower crops independently at 2706 and 3000. The lab conversation has a flat lower screen, so also sample the file menu at 1080 in a separate run.

For device QA use CARA_BENCHMARK_FRAMES=3000, CARA_PACED_BENCHMARK=1, CARA_PROFILE_NO_ADAPTIVE_PRESENTATION=1, CARA_ADAPTIVE_GUEST_CPU=0, CARA_MAX_SPEED_PERCENT=100, CARA_CPU_BACKEND=fastinterp, CARA_HOST_CPU_TIMING=1, CARA_REFRESH_TIMING=1, CARA_TIMING_WINDOW_FRAMES=120, CARA_GLES_PARITY_START=2706 and CARA_GLES_PARITY_COUNT=1. Use the same local pipeline archive for both arms. Separate launch and shader learning from warm timing. p99 is the 2,970th sorted elapsed interval. CPU figures use process CPU after refresh 480.

### M4 iPad

The experimental warmup worker used learned configurations for 49 shader pairs. Extra first-draw blend and attachment configurations reduced refresh 2630 from 88.01 to 23.44 ms in a separate comparison. This requires private training data. The shipped cache policy is unchanged.

| Sampler prototype | CPU ms/refresh off → on | Whole replay p99 ms off → on |
| --- | --- | --- |
| First pair | 13.936 → 13.577 | 22.11 → 22.46 |
| Warm, reversed order | 13.990 → 13.882 | 21.41 → 21.55 |

All 21 steady windows used less CPU in each pair. The small p99 increases remain a concern. The change targets CPU cost.

### iPhone 17e

The initial learning run took 1,287 ms at refresh 310. Exclude it from the following comparison. The six runs used the integrated rasterizer and decoder inside the private worker harness. Each used the same phone archive, prepared 50 programs and matched the M4 workload and both LCDs at both lab checkpoints. Each issued 2,257,297 GPU draws with 3,000 submitted presentations and zero coalescing.

| In run order | Process CPU after 480 (ms) | Mean refresh (ms) | p99 (ms) | Worst ms @ refresh | 2630 (ms) |
| --- | ---: | ---: | ---: | ---: | ---: |
| Off | 24.16 | 23.18 | 31.23 | 63.07 @ 310 | 18.39 |
| On | 22.99 | 22.16 | 32.37 | 41.96 @ 147 | 19.38 |
| On, split pacing | 23.56 | 22.61 | 33.90 | 41.51 @ 1553 | 18.60 |
| On, split pacing | 24.10 | 23.10 | 34.22 | 62.47 @ 310 | 19.67 |
| On | 26.32 | 24.91 | 35.48 | 54.57 @ 539 | 20.60 |
| Off | 23.92 | 22.89 | 35.39 | 45.28 @ 310 | 22.00 |

Every run ended in serious thermal state. CPU savings reversed with order. This test shows rendering parity at sampled points and no consistent 17e speedup. Repeat after cooling between runs before attributing differences to sampler reuse.

The private pacing trial spent up to 6 ms of existing idle time before presentation and reserved 4 ms before the original deadline. First-300 p99 varied from 21.79 to 32.70 ms. No reliable whole-replay gain justified delaying input feedback. Keep the original scheduler.

The standard iOS executable with predictive compilation enabled also passed a separate 1,500-refresh 17e run without the experimental worker. Both LCD crops matched the reference at 1080 and 1500, with 1,056,057 GPU draws.

## Cooler iPhone 17e follow-up

The private harness held emulation until iOS reported nominal thermal state for 12 consecutive one-second samples before every launch. Keep the same phone archive and compare the same 25 windows and LCD crops described above. Recording was off. Each replay ended at fair thermal state. Use the unplugged comparisons below for sustained costs. Battery percentage was unavailable and CPU time cannot establish battery drain.

The initial detailed run with a local shader archive still stalled at first draw. Refreshes 310 and 317 took 1,056 and 902 ms, with 938 and 804 ms in draw submission and 83 and 82 ms in explicit shader compilation. At 2630 the split was 84 and 12 ms in a 114 ms refresh. The driver cache was not controlled. Repeated launches reduced these stalls, so isolate them from buffer changes.

After refresh 480, 20 of the slowest 25 refreshes spent more than 2 ms inside stream mapping. A second probe timed glMapBufferRange and identified every call over 1 ms as a uniform-buffer wrap. Replacing storage on the same name with glBufferData before the invalidate map produced 466 slow calls in both arms. Delaying the switch back to the vertex texture unit on input hits also had little effect (17.685 to 17.676 ms mean, 22.925 to 22.966 ms p99). Neither experiment is in the renderer.

### Two uniform buffers

On iOS GLES, set CARA_IOS_ROTATE_UNIFORMS=1 before creating the rasterizer. The candidate allocates one additional 4 MiB store at the first wrap and swaps complete GL objects. Every wrap still uses an invalidating map and repopulates all live blocks. The alternate name gives the previous draw stream time to finish. No fence is assumed signaled. Ordinary maps within a buffer still use disjoint ranges.

Same executable within each pair. Run order was rotation, original with per-refresh phase tracing, then original, rotation without that tracing. CPU is whole-process CPU per refresh. Map, submit and present are elapsed means after 480. Columns in ms except count. Read nested times separately.

| Run | Mean | p99 | Worst | Last 600 | CPU | Map | Submit | Present | Maps ≥1 ms |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Trace, rotation | 17.547 | 22.437 | 56.016 | 18.176 | 16.167 | 0.030 | 2.826 | 0.301 | 0 |
| Trace, original | 17.648 | 22.872 | 47.836 | 18.349 | 16.024 | 0.516 | 2.760 | 0.556 | 446 |
| Original | 17.672 | 22.868 | 77.128 | 18.157 | 16.154 | 0.490 | 2.797 | 0.410 | — |
| Rotation | 17.401 | 20.647 | 44.575 | 17.939 | 16.101 | 0.018 | 2.792 | 0.426 | — |

The paired runs explicitly selected the new path. The iOS GLES build now defaults to rotation. Set CARA_IOS_ROTATE_UNIFORMS=0 to compare the original. The 446 measured slow mappings in the original totaled 1,271 ms. In the pair without detailed tracing, mapping fell 0.472 ms and presentation rose 0.016 ms after 480. Submission was nearly unchanged. Whole-run time fell from 53.017 to 52.203 seconds. The traced pair showed a smaller gain and higher CPU cost, so the evidence supports a pacing benefit only. All runs still issued 2,257,297 GPU draws and submitted all 3,000 refreshes. Both screens matched at 2706 and 3000.

Upstream comparisons

- [Dolphin OGLStreamBuffer](https://github.com/dolphin-emu/dolphin/blob/master/Source/Core/VideoBackends/OGL/OGLStreamBuffer.cpp) uses fences to protect ranges of a ring. Measure this against rotation if memory becomes limiting. Never map an in-flight range unsynchronized.
- [Neroli's cache arena](https://github.com/JMillz269/Neroli/commit/866963a85ccf0a3899482bc0a3dec59409e63ca7) packs decoded blocks into a bounded ring and invalidates chain targets at reclamation. Cara uses fixed-size blocks with 16-bit link slots. Raising the capacity alone cannot reproduce this.
- [Neroli's interpreter predecode](https://github.com/JMillz269/Neroli/commit/f808fb3a8544eb0aba24c3b478238471a2df7499) spends frame slack on future blocks. Its benefit is bounded by actual decode time. The [tail-call handler experiment](https://github.com/JMillz269/Neroli/commit/a9d6321822d266474674f29b39293ab8a9778ddd) instead targets steady-state execution.

### What still costs CPU

Keep the diagnostic run separate from timing. With rotation and the CaraInterp cache profiler enabled, the last 600 refreshes averaged 9.93 ms of guest execution including memory, 6.08 ms of graphics commands, 0.54 ms of system calls, 0.20 ms of other work and 0.03 ms of DSP on the emulation thread. The instrumentation adds work. These CPU categories do not add to elapsed time.

Of 121,820 allocation-miss decodes, 1,936 were timed. Subtracting the mean of 32 calibration samples gives an estimated 90.6 ms across the replay, about 0.030 ms per refresh. The real opportunity is repeated execution. The cache counted 52,579,119 self links, 606,934,423 primary links and 180,354,938 fallback dispatches. The two most frequent resident blocks were an indexed word load, compare against zero and conditional branch, then an increment, register comparison and conditional branch. The two matching indexed-load blocks together accounted for 13.57 million executions in the resident sample. These are frequencies, not CPU shares.

Only one of four guest cores decoded blocks in this run. Each cache reports 22,459,552 owned bytes. The three inactive caches represent about 64 MiB of capacity, not measured resident memory. Test lazy allocation independently with first execution, resets, serialization, invalidation and multicore workloads before assuming real savings.

[Apple's resource conflict guidance](https://developer.apple.com/library/archive/documentation/3DDrawing/Conceptual/OpenGLES_ProgrammingGuide/OpenGLESApplicationDesign/OpenGLESApplicationDesign.html) supports rotating resources. For cold stalls, [Apple's first-use guidance](https://developer.apple.com/videos/play/wwdc2019/611/) suggests matching the draw state at warmup. Measure launch through first play to catch any delay moved earlier.

One more comparison with rotation on, profiling off, same archive and workload. The existing CARA_FASTINTERP_SECONDARY_LINK=1 shortcut ran first, followed by a fresh process with the flag unset. Both passed the 25-window ledger and exact LCD checks at 2706 and 3000. The separate file-menu rotation replay matched at 1080 and 1500.

| Secondary link | Mean ms | p99 ms | Worst ms (310) | Last 600 ms/refresh | Process CPU ms/refresh | Slowest 120 ms/refresh |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| On | 17.264 | 21.009 | 64.260 | 17.758 | 15.816 | 19.138 |
| Off | 17.550 | 21.629 | 59.980 | 18.115 | 16.247 | 19.673 |

The shortcut saved 0.431 ms of process CPU against this repeat. The earlier rotation-only run had a lower p99 and the worst refresh here regressed. Keep the shortcut experimental until a counterbalanced comparison across titles confirms it. No result establishes full speed or battery savings.
