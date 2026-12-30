# iOS GLES texture setup and frame pacing

The iOS GLES rasterizer now keeps up to 16 idle sampler objects per 2D texture unit. A hit swaps the selected object into the active slot. On a miss at capacity, Cara updates the active object in place. The cache follows rasterizer lifetime. Cube samplers stay independent.

The key describes effective GL state, including the initial GL minification filter, border color and both LOD bounds. Compare against the mutable path by setting CARA_IOS_SAMPLER_REUSE=0 before creating the renderer. The host-side comparison covered 600,000 modeled transitions, including saturation and opt-out. An earlier instrumented M4 prototype counted 663,916 hits and 25 new objects, reducing sampled sampler parameter writes from 776,624 to 150.

The ARM64 iOS GLES decoder expands aligned ETC1 and ETC1A4 rectangles in 4×4 blocks. Other cases retain the scalar path. On the development Mac the extracted decoder matched the scalar reference for 8,960,160 randomized pixels, including partial rectangles with untouched surroundings.

## Dark Moon replay

Use a local US copy with the same initial save. Start from boot, press A at refresh 60 and every 150 refreshes through 2760. Keep FastInterp, 1×, fixed guest CPU and cap at 100%, audio on, frame skip off. Record 3,000 refreshes with 120-refresh windows. Check guest ticks, core ticks, PC, draw requests, command lists and upper screen swaps across all 25 windows. Compare the 400×240 upper and 320×240 lower crops independently at 2706 and 3000. The lab conversation has a flat lower screen, so also sample the file menu at 1080 in a separate run.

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
