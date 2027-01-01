# Predictive shader compilation on Apple devices

Use **Settings → Shaders → Predictive Shader Compilation** in the Mac OpenGL build or **Settings → Display → Predictive Shader Compilation** on iPhone and iPad. Reopen the game after saving. Automatic game tuning is the default for new settings. On Mac, choose Automatic, On or Off in the shader menu. Existing explicit On and Off settings are preserved. Automatic only enables prediction on tested hardware and game settings. No Mac profile qualifies yet. On iPhone and iPad, turn off Automatic game tuning to reveal the manual switch. Keep the speed limit enabled so the frame pacer can offer spare time.

On iPhone SE (third generation), Automatic game tuning also enables prepared vertex indices for the tested Luigi title (0004000000055F00) on OS build 24B156. Use CaraInterp, GLES hardware shaders, 1× resolution, fixed 100% clock and speed, no skipping, and no LCD effects, stereo or custom textures. Accuracy mode supplies the clock, speed and skip settings. Reopen the game after changes. This profile leaves shader prediction and upload reuse unchanged. A memory warning disables vertex reuse until renderer recreation. See the [SE3 measurements](carainterp-performance.md#longer-se3-prepared-index-check-and-memory-pressure).

The first play records shader pairs as Cara encounters them. Later sessions can prepare matching pairs from the local archive before the next draw. New effects can still pause the game on first use. A matching archive does not guarantee the driver has finished compiling its internal pipelines.

## Cache controls

The Mac Shaders tab and iOS **Settings → Library & storage** show how much space the shader archives occupy. Stop the game and choose **Clear Shader Cache** to remove them for all games. Cancel leaves everything in place. Removal excludes saves, covers, texture packs, symbolic links, temporary files and driver-managed caches. Cara learns shaders again as the games run.

The archive is local to the title, backend and driver environment. Cara compares the shader-generator signature, binding schema, selected shader options, GPU, OS, GL versions and supported binary formats before using an archive. Invalid lengths, checksums or identities cause a cache miss. New data replaces stale records using the existing temporary file and rename path. When prediction is enabled, a rejected binary loses its blob and falls back to source. Changes in resolution alone do not require a blanket purge.

## Scheduling

The archive retains the order in which shader pairs first appeared. At startup, the predictor considers only the selected vertex mode. Valid program binaries can use the existing fast restore. Remaining eligible pairs enter a queue. While pacing, at most one source pair is attempted per refresh. The required slack starts at 4 ms and grows with measured preparation cost. A driver call already in progress cannot be preempted.

On Mac, the GL command producer defers a prediction if it has a pending guest batch or an occupied worker queue. It uses the existing context wrappers and rechecks the deadline before starting. On iOS, compilation runs only with the matching EAGL context current. This uses frame pacing slack on the existing context, without a second compiler context. Prediction never changes the selected guest program. Real draws can win the race and use the regular compile path. An unused or failed prediction does not skip a guest draw. Native Metal, Android and the optional geometry-shader path have separate policies.

## Manual verification

1. Start with an isolated user directory and the same game, inputs, CPU backend, clock, frame skip and speed limit for every comparison. Enable prediction, play through a scene, then close normally. Confirm the title archive exists in the cache folder.
2. Compare two plays using identical copies of the learned archive. For diagnostic Mac launches, set `CARA_NATIVE_SHADER_CACHE=1` for both and vary `CARA_MAC_PREDICTIVE_GL` between `0` and `1`. For iOS use `CARA_IOS_PIPELINE_CACHE=1` and vary `CARA_IOS_PREDICTIVE_GLES`. Leave these environment overrides unset when testing the UI.
3. Check the queue count, completed predictions and late count in the emulator log. Compare startup and whole-refresh times separately. Match guest ticks, PICA requests and captures of both LCDs. Check normal worker and direct-context runs. With an uncapped session, do not expect background links.
4. Confirm the Mac per-game setting survives reopening and the global choice stays unchanged. With a game open, cache clearing should be unavailable. From the library, try Cancel and then confirm clearing. Verify other files are unchanged and a later session rebuilds the cache.
5. In a disposable directory, substitute an incompatible or truncated archive. Verify normal rendering and subsequent replacement. Run the standalone archive and storage tests from the repository root.

```sh
clang++ -std=c++20 tests/ios_pipeline_cache_test.cpp -o /tmp/cara-cache-test && /tmp/cara-cache-test
clang++ -std=c++20 tests/apple_shader_storage_test.cpp -o /tmp/cara-storage-test && /tmp/cara-storage-test
```

## Qualifying an automatic profile

Automatic changes shader scheduling only. It cannot change game logic, lower the guest clock, skip frames, select a high resolution or bypass the normal shader cache identity checks. A manual choice wins. The first measured profile covers Dark Moon USA on iPad16,3 with iOS build 24C69, CaraInterp, GLES hardware vertices, 1×, a fixed 100% clock, a 100% cap, frame skip off and no optional display effects or texture replacements. Unmatched hardware, OS builds and games use the usual cache policy. Profiles ship with the app. No background upload or remote tuning service is involved.

At game start, the emulator log now states whether the exact measured profile was selected or which setting prevented it. The qualification tool rejects a different renderer or OS build, any coalesced host presentations, stereoscopic output, a different ROM filename or New 3DS mode, and any mismatch in the guest ledger or either LCD capture. These are gates for **adding a profile**, not claims that every game has been optimized. A source or driver change still requires a new matched replay before its performance benefit can be claimed.

Dynamic resolution is not enabled by Automatic: the 4× M4 fence probe below did not provide a usable GPU-pressure signal. Shader linking while the app is paused or in the library is also not enabled; the current predictor uses spare time between paced refreshes on the active GL context. Both need separate device measurements before becoming automatic.

The private replay captures stay local. Each run folder contains PLAN.json, RESULT.json, details.json and data/emulator.log. Use the same device, build, game revision, input schedule, save and shader archive. Alternate the order of the two modes. Run from the checkout with paths to four different captures.

```sh
python3 tools/qualify_apple_warmup.py warmD960 predictD960 warmE960 predictE960
```

The tool prints a candidate for ios/game_tuning.h only when both pairs meet the timing limits and both panels, guest counters, build, settings and device match. Review the archive and game revision separately before adding the row. The first PICA log marker must advance by 10 ms or more in both pairs. Tolerances for noise are 0.05 ms mean, 0.25 ms p99, 0.5 ms worst and 2% process CPU. Revalidate after changing the renderer. Remove profiles that no longer qualify.

### December 29 development replays

960 paced refreshes, warm application cache, driver cache retained. Measurements in milliseconds. The first graphics marker measures time from log start. It excludes application launch before logging. Process CPU sums work across threads.

| M4 run | First graphics | Mean | p99 | Worst | Process CPU per refresh |
| --- | ---: | ---: | ---: | ---: | ---: |
| Usual D | 665.16 | 16.736 | 27.77 | 46.95 | 10.95 |
| Predict D | 598.55 | 16.737 | 27.82 | 46.93 | 11.10 |
| Predict E | 569.40 | 16.736 | 27.62 | 46.12 | 11.11 |
| Usual E | 657.14 | 16.736 | 27.51 | 46.40 | 11.09 |

Both LCDs matched at 600 and 960. All four runs had the same guest ledger. The worst refresh was 310 in each. The measured gain was earlier graphics startup. There was no consistent improvement in frame tails or process CPU. These comparisons forced the two modes through the benchmark overrides. The automatic selector was checked separately.

On the M1, JIT and OpenGL with the same Mac input script, 100% guest CPU, a 100% cap and a copy of the same warm Mac archive per run gave these results. The script differs from the iPad input schedule. Times span refreshes 0–960 between GPU-complete boundaries. Cache preparation before the first boundary is excluded. Background host activity makes the absolute figures noisy.

| M1 run | Elapsed per refresh | Emulation thread | Render worker | Process CPU |
| --- | ---: | ---: | ---: | ---: |
| Usual 1 | 19.10 | 7.82 | 6.40 | 15.26 |
| Predict 1 | 20.92 | 8.20 | 7.40 | 16.76 |
| Predict 2 | 25.03 | 8.06 | 7.04 | 16.42 |
| Usual 2 | 20.66 | 7.96 | 6.87 | 15.95 |

Mac guest ticks and pixel hashes for both LCDs agreed at 600, 900 and 961. All four runs closed cleanly with no GL errors. Mac queued 54 pairs when forced. The logs did not show a completed prediction queue. Keep ordinary prewarming for Mac Automatic until a matched run demonstrates a gain including startup.

## M4 resolution check

On the same 960-refresh M4 startup, with smoothing and the approximate LCD preset enabled, the two-screen capture measured 800×960 at 2× (20.289 s), 1200×1440 at 3× (20.673 s) and 1600×1920 at 4× (23.617 s). The 1× timing table used the normal display settings, so this is not a resolution-only comparison. Both screens showed file selection at 600. At 960 the lower LCD was solid by design on the 1× reference and the higher resolutions. Keep 1× for speed. A fixed internal scale mainly affects 3D geometry. Text and pre-rendered art can stay at their original resolution.

A separate 4× experiment polled the previous GLES fence at zero timeout just before presentation, with a downshift threshold of six consecutive late fences. It never triggered, even in the slow part of the replay. The test took 23.709 s. Both complete LCD captures matched fixed 4× exactly. The signal cannot distinguish a slow frame from work already drained before the poll. Do not enable it as a dynamic mode. A reliable device GPU duration measurement and coverage of render-target invalidation across live transitions remain open.
