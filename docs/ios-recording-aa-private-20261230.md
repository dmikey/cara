# iOS recording and upper-LCD AA private experiment

## Matched M4 recording baseline

Physical M4 iPad, private QA bundle `org.cara.m4games.d1229`, Luigi replay from the same installed ROM and shader cache. Both runs used FastInterp, fixed 100% guest CPU, 1× internal resolution, 100% speed cap, 960 paced refreshes, audio on, adaptive CPU off, and frame skip off. Launch arguments were `-rom Luigi.3ds -movieLimit30 YES -movieStacked NO -movieShowFPS NO`. Both set `CARA_BENCHMARK_FRAMES=960`, `CARA_PACED_BENCHMARK=1`, `CARA_REFRESH_TIMING=1`, `CARA_BENCHMARK_CAPTURE=1`, `CARA_ADAPTIVE_GUEST_CPU=0`, `CARA_PROFILE_GUEST_CPU_PERCENT=100`, `CARA_MAX_SPEED_PERCENT=100`, `CARA_BENCHMARK_AUDIO=1`, and `CARA_PROFILE_MOVIE=1`. Recording run additionally set `CARA_RECORD_NEXT_GAME=1`. This starts recording before the first game frame. Neither app data nor ROM was committed.

Percentiles below use sorted refresh elapsed times and linear interpolation at `(N-1)*p`, with N=960. Worst index is one-based.

| Run | p50 ms | p95 ms | p99 ms | Worst ms (refresh) | Speed |
| --- | ---: | ---: | ---: | ---: | ---: |
| Control | 16.723 | 19.130 | 26.816 | 49.341 (310) | 59.747 fps |
| 1080p PiP recording | 16.701 | 18.828 | 27.646 | 49.336 (310) | 59.732 fps |

Both output `benchmark-frame.rgba` files were byte-identical (SHA-256 `332bf81c242c118da8f91465844c660cf52cd0473c0e288c99b4027aa39baacc`), with no GL errors and both LCDs present. The 1920×1080 H.264 file has 481 frames in 16.075 s, 29.92 average fps, consistent with the 30 fps limit. Its first encoded frame is the black boot frame; a late frame shows Luigi's title above and Start/menu below in PiP. The container's `r_frame_rate=600/1` is timestamp resolution, not actual delivery cadence.

The recording profile is for the existing Core Image compositor (`gpu` and `gpuWait` counters zero), not the optional `CARA_MOVIE_GPU=1` compositor. `capture` cost 11.624 ms over 960 calls, mean 0.012 ms per refresh, with a 3.36 ms max. For 481 outputs, `compose` cost 1044.001 ms total, mean 2.171 ms and max 89.046 ms; `render` cost 951.943 ms total, mean 1.979 ms and max 28.691 ms. `render` is inside `compose`, so the two are not additive. `writer` cost 72.812 ms total, mean 0.151 ms and max 0.529 ms. The 60.643 ms maximum encoder backlog occurred on the recording worker; no matching 60 ms worst refresh appears on the emulation thread. This is a single run, so the p99 change is descriptive rather than a stable regression estimate. CPU/GPU energy and peak memory were not measured in this pair.

The GLES source captures the LCD pair after native-resolution rendering and optional lossless framebuffer scale, then composes a separate 1080p PiP frame. This physical replay verifies the 1× path only; 2×–4× source fidelity still needs direct pixel and cost checks. The PiP source includes emulator LCD shader effects. The on-screen control layout is not baked into the movie.

## Private upper-LCD edge smoothing

Branch-only prototype selected by `CARA_IOS_UPPER_EDGE_AA=1`, independent of the public Smooth edges setting so matched private replays keep Smooth off in both runs. With the environment flag absent, the public Smooth shader and default presentation remain unchanged. In the private shader, the lower LCD remains at its unfiltered center sample. In the existing LCD pass, four diagonal taps are constrained to the top display's sampled UV rectangle, including the stereo right eye. A luma spread controls a blend of at most 35%, so flat areas keep the center color. The lower LCD gets an empty filter rectangle and uses its original center sample. There is no extra full-screen pass or render target. This adds four texture samples per upper pixel when enabled, so adoption requires a physical on/off comparison of whole refresh, p99/worst, image quality, both LCDs, and recording.

The `CARA_MOVIE_GPU=1` compositor should first be compared with this measured Core Image fallback using the same 960-refresh workload, 30 fps cap, cold/late movie frames, and whole-frame + worker costs. AA must remain private unless the device proof supports it.

## GPU compositor comparison on the same M4

A third 960-refresh replay used the exact same QA app, game file, cache, options, and `CARA_RECORD_NEXT_GAME=1`, adding only `CARA_MOVIE_GPU=1`. The GPU compositor reported p50/p95/p99 **16.704/18.792/26.903 ms**, worst **48.425 ms at refresh 310**, and 59.747 fps. The final stacked LCD capture remained byte-identical to both earlier runs, with no GL errors. The 1920×1080 H.264 MP4 contains 481 frames over 16.088 s (29.90 fps); inspected first and late decoded frames show the initial black boot frame and both PiP panels at the title screen. This is one matched pass, not a repeated statistical result.

For 481 encoded outputs, `compose` fell from **2.171 to 1.414 ms mean** and its maximum from **89.046 to 31.443 ms**. GPU-path `gpu` cost **648.812 ms total** over 480 calls, **1.352 ms mean**, while `gpuWait` cost **632.986 ms total**, **1.319 ms mean**; these are nested in `compose` and are not additive. Encoder backlog fell from **103.880 to 8.962 ms total**, with the maximum falling from **60.643 to 0.219 ms**. Recording capture itself was **0.013 ms mean per refresh** versus 0.012 ms with Core Image. The GPU path had a **252 ms one-time preparation** recorded on the movie worker, and `writer` time rose from 72.812 to 88.456 ms total. End-of-replay physical footprint was **746.14 MiB** with recording off, **777.02 MiB** with Core Image, and **764.22 MiB** with the GPU compositor; these are final samples, not peak memory. Thermal state was normal (0) in all three. Battery level was 80% and charging; energy and unplugged drain were not measured.

The GPU compositor improved worker costs and did not worsen the observed worst refresh, but this one scene and one pass do not justify changing the default. Repeat at 2×/4×, during gameplay transitions, and on a smaller phone before switching the public path.

## Upstream filtering comparison

Azahar [PR #2554](https://github.com/azahar-emu/azahar/pull/2554/commits/ca72f68763f6bcdf7b5e14b4cab0b54e89910d77) reports that nearest scaling for **internal surface blits** fixed low-resolution textures and Virtual Console border blur at higher internal resolution. This is separate from the player-selectable game texture sampler. Cara's `gl_rasterizer_cache.cpp` currently uses `GL_LINEAR` for scaled color blits in `BlitTextures`, even on GLES; same-size GLES copies use `GL_NEAREST`. At 2×/4×, the path also uploads guest-sized data into a scaled surface and downloads a scaled surface into guest-sized data. Those boundaries need exact-pixel classification. Mipmap-level copy (~3306) and cube-face copy (~3398) also use linear and should be measured separately, because they may have genuine resampling requirements. No filter has been changed from this research.

Azahar [PR #2053](https://github.com/azahar-emu/azahar/pull/2053) added multisample AA to Vulkan and GLES, with a GLES resolve-after-draw change in its history. Cara's optional LCD edge pass avoids per-draw target resolves, but its four extra upper-screen taps still require whole-frame device proof. Azahar's current GPLv3+ code is not copied into Cara's GPLv2+ source. A public-facts Bedrock follow-up was attempted but AWS authentication had expired; these observations come from primary source and Cara code, not a model response.

## Prototype verification

The private upper-LCD AA shader passed `git diff --check`, offline GLSL ES 3.0 validation of both the new edge variant and existing Smooth variant with `glslangValidator`, and a full unsigned iOS GLES arm64 build using Xcode 27.3. A subsequent private-only selector adjustment for a clean Smooth-off A/B still needs a targeted rebuild. These checks prove syntax and linkage of the earlier selector, not visual parity or acceptable GPU cost. The AA branch was not installed on the M4; the device comparison above used the existing QA binary without the AA prototype.
