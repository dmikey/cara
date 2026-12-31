# M1 Metal JIT draw queue: matched Luigi replay

The current private native Metal path still costs more CPU than OpenGL on the same M1 Luigi lab intro. With four JIT guest cores, native 1×, a fixed 100% guest clock, frame skip off, a 100% speed cap, and identical scripted inputs, Metal used **14.749 ms process CPU per refresh** in refreshes 2401–2800 versus **12.649 ms** for OpenGL. The **2.100 ms/ref gap is in kernel CPU**: Metal user/kernel were 10.745/4.003 ms/ref and OpenGL were 10.882/1.766 ms/ref. This is a measured renderer/driver boundary cost, not evidence that guest JIT is slower on Metal.

| Backend | Process CPU/ref | Owner CPU/ref | Elapsed p50 | Elapsed p99 | Worst refresh in window |
| --- | ---: | ---: | ---: | ---: | ---: |
| Metal, 64-draw groups | 14.749 ms | 10.243 ms | 17.151 ms | 110.803 ms | 168.316 ms at 2754 |
| OpenGL | 12.649 ms | 11.506 ms | 16.834 ms | 40.859 ms | 66.927 ms at 2499 |

These are one quiet bracket, not a cross-title or energy result. Metal's full-run cold maximum was 1.258 s at refresh 515; the OpenGL full-run maximum was 0.664 s at refresh 1159. The trace does not identify either pause as exclusively shader compilation. Package power, GPU occupancy, and thermals were not measured.

## Replay validity

Both executables were built from `3b6dcd10` with Xcode 27.3, CPU JIT enabled, and the same pinned shader compiler sources. Metal binary SHA-256: `12c1e68904c1c1368bedaa81d5ce066c99b470f7b917e6652ccb3b9d72c035c3`; OpenGL binary SHA-256: `2f8320d1c56a5768dd82a0dce18a5643dff83474b2a8831c3250b492e5d42093`. The five later commits on main at the time of the run affected iOS GLES and reports, not native Metal.

The runner used new private data directories with the same 32 KiB system config, pressed A at refreshes 60 through 2850 in steps of 150, and released six refreshes later. The ledger's 3001 shared rows (0–3000) matched exactly in guest ticks, all four PCs, draw requests, command lists, display transfers, texture copies, fills, software vertex draws, and skipped draws. Both backend captures showed the same Luigi lab scene on the upper panel and expected purple lower panel. The frontends produce different presentation sizes, so their output pixels were not claimed identical. Metal's repeated captures at 800/1600/2400 were byte-for-byte identical across the 64- and 128-draw experiments.

The first attempted bracket was **invalid**. In native Mac diagnostics, OpenGL calls `GetGPUCompletionPolicy(false)` while the Metal test frontend selected the saved Performance policy. This left P3D/PPF guest completion timing off on OpenGL but on in Metal, causing different game progress and roughly twice the guest draw count on OpenGL. The corrected bracket explicitly set `CARA_EXPERIMENTAL_P3D_COMPLETION=1`, `CARA_EXPERIMENTAL_PPF_DEPENDENCY=1`, and `CARA_GPU_COMPLETION_SOFT_KNEE=1` on both, before loading the core. This override belongs in the benchmark harness; it is not a production renderer change.

Reproduction settings: `CARA_CPU_BACKEND=jit`, `CARA_PROFILE_GUEST_CPU_PERCENT=100`, `CARA_MAX_SPEED_PERCENT=100`, `CARA_NATIVE_DIAGNOSTICS=1`, `CARA_NATIVE_SCRIPT_ONLY_INPUT=1`, `CARA_NATIVE_BENCHMARK=1`, `CARA_NATIVE_REPLAY_LEDGER=1`, `CARA_NATIVE_REPLAY_TASK_COUNTERS=1`, `CARA_NATIVE_REPLAY_THREAD_CPU=1`, and `CARA_COMPAT_CAPTURE_INTERVAL=800`. The private `sdl2-config.ini` set Performance mode, fixed 100% guest clock, `adaptive_frame_skip=false`, native `render_scale=1`, and asynchronous Metal shaders off. Metal used `tools/mac_metal_restored_profile.json`. Keep the actual ROM, system config, images, logs, and raw ledgers private.

## Where Metal spends the time

The separate instrumented 3000-refresh Metal run recorded 817,957 draw preparations and 21,107 render encoder starts. Its nested elapsed scopes include `bind_total` 20.638 s, `record_total` 11.616 s, `encode_total` 5.873 s, and attachment/LUT lookup 10.619 s; these **overlap and must not be added**. It recorded 7,671 full-queue reserves and 7,684 pressure waits totaling 29.87–29.90 s elapsed. In the 2401–2800 window, 3,249 tracked draw command buffers had a 7.85 ms median GPU span. The span sum overlaps across buffers and is **not GPU utilization**. This points to Metal draw submission and queue pressure as the next measured targets, while the task counters identify the extra kernel CPU. The elapsed scopes alone do not assign all kernel CPU to a specific API call.

## 128-draw group experiment

`CARA_METAL_DRAW_GROUP_LIMIT=128` is an existing optional path. In an instrumented comparison it cut encoder starts from 21,107 to 14,720, full-queue reserves from 7,671 to 1,307, and pressure wait from 29.898 to 4.043 s. Upload-arena wait increased from 3.190 to 5.233 s, so some wait moved, but the measured combined waits fell. All guest ledger rows and selected Metal capture bytes matched the 64-draw control.

The uninstrumented 64 → 128 → 64 bracket did **not** establish a stable CPU win:

| Group limit | Process CPU/ref | Elapsed p50 | Elapsed p99 | Worst in window |
| --- | ---: | ---: | ---: | ---: |
| 64, first control | 14.749 ms | 17.151 ms | 110.803 ms | 168.316 ms |
| 128 | 15.334 ms | 29.258 ms | 66.475 ms | 78.838 ms |
| 64, repeat | 15.892 ms | 32.391 ms | 74.706 ms | 94.148 ms |

The 64-draw control drifted by 1.143 ms CPU/ref and 15.240 ms p50 between its two runs despite identical guest work and capture bytes. FileProvider, Spotlight, and ML host workers were active during the later runs; sparse process snapshots do not prove they caused the drift. The 128-draw policy remains **off by default**. It needs a stable repeated bracket and another scene before adoption. No source optimization was committed from this experiment.

## Upstream and model review

The [SDL Metal backend](https://github.com/libsdl-org/SDL/blob/main/src/gpu/metal/SDL_gpu_metal.m) can bind several vertex buffers in one call. Cara already groups compatible passes and reuses many pipeline, raster, and fragment-buffer bindings; the measured queue pressure takes priority over changing its few vertex buffer calls per draw. A bounded AWS Bedrock Runtime review of Cara's public upload helper suggested only a no-op formatting change, work already present, and a row-copy flattening that would ignore Metal row pitch. All three suggestions were rejected after source inspection. No ROM, save, raw capture, or private trace was sent to Bedrock.

Next: profile a draw-group command buffer's vertex and tiler GPU cost alongside kernel entry points on a quiet host, then try a change that reduces command submissions without increasing encoder pass lifetime or shifting queue waits. Keep 100% guest work, both panels, and the full refresh tail in each comparison.
