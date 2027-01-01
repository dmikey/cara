# Cara Motion • private evaluation

Keep the guest at full speed with frame skipping off. Test one generated upper-screen midpoint between adjacent originals. The lower screen uses the newest real image every time. Both screens remain authoritative on original frames. The extra display slot can delay the upper original by about 8.33 ms at 120 Hz, plus queue and synchronization costs. The two panels can represent different instants during that slot. A 30 fps title repeating guest frames still has only 30 distinct source images per second.

## Integration

Configure the existing iOS GLES build with -DCARA_PRIVATE_MOTION=ON. Verify the bundle contains cara_motion.txt and CADisableMinimumFrameDurationOnPhone is true. On a supported iPad, enable Library → Settings → Display → Cara Motion → Smooth motion (also in Advanced) and reopen the game. The session keeps the chosen resolution, filtering, supported anisotropy and scaling. It uses a fixed 100% guest clock, 100% speed and no adaptive frame skipping. The regular build excludes the feature. The private test bundle can opt in by setting CaraMotionTestDefault to true in its Info.plist. A saved switch value overrides that default. CARA_MOTION=1 or 0 overrides both for diagnostics.

The performance bar still shows game FPS. The smaller caption reports the recent delivered presentation rate only when generated images were presented. Enable the performance bar in Settings → Controls for the current skin orientation. A label such as **Motion 118 Hz** confirms the display presented interpolated frames in the latest interval. The large number remains game FPS. **Wait** means insufficient samples, **Native** means originals only and **GLES** indicates fallback. The switch records a preference even while 120 Hz is unavailable. A game may present duplicate frames. Low Power Mode, serious thermal pressure, recording, fast-forward or incompatible renderer settings may disable the path. Restart the game after fallback.

The producer blits to a six-slot Core Video pool. A separate display link polls GL fences without waiting. A serial queue acquires Metal drawables. Bidirectional tile search, local color checks and forward/backward consistency reject uncertain motion and newly revealed pixels. The latest real pixel is the fallback. Matching glyphs are protected heuristically. A backlog favors real frames. History is invalidated across discontinuities. No guest code reads the display clock.

### Scaled presentation

The shared atlas uses the GLES render dimensions at 1× through 4×. The search grid stays at 50 by 30 tiles. Each search displacement is measured in guest pixels and converted to full-resolution pixels before synthesizing the upper LCD. The lower LCD always comes from the current atlas. At 4× the six shared BGRA surfaces use about 70.3 MiB before row padding.

The compositor emulates the GLES nearest staging step in the fragment shader. Each LCD uses its own clamped samples. A fractional viewport on either LCD can require staging both. New layouts, pause and restore invalidate old frame history. If setup or submission fails, the ordinary presentation path retains the same resolution.

## Reproduce from the repository root

Use a current Apple SDK with MetalFX interpolation headers. Run the GPU test on a Mac with Metal available. Pass the absolute path to the extracted fixtures directory. The probe writes generated.bgra there. MetalFX requires runtime support. Missing MetalFX output means untested.

```sh
xcrun clang++ -std=c++20 -O2 -fobjc-arc -framework Metal -framework Foundation tests/cara_motion_scaling.mm -o /tmp/cara-scaling
/tmp/cara-scaling
xcrun clang++ -std=c++20 -Iemulator/src tests/cara_motion_test.cpp -o /tmp/cara-clock
/tmp/cara-clock
xcrun clang++ -std=c++20 -O2 -fobjc-arc -mmacosx-version-min=15.0 -framework Foundation -framework Metal -framework MetalFX tools/cara_motion_probe.mm -o /tmp/cara-probe
/tmp/cara-probe emulator/src/ios/cara_motion.metal /absolute/path/to/fixtures
```

## What is verified

The Apple M1 probe measures native-resolution synthetic inputs. The full airship midpoint scores 1.424 mean absolute RGB levels versus 7.077 holding the newer input. The stationary HUD scored zero. The moving object's revealed edge scored 1.282. Other scene scores use the probe's regions. The compositor checks the expected panel mapping including the generated image and asymmetric lower panel. Its zero mismatches measure placement and fidelity to the supplied textures. They do not establish perfect interpolation. Compute timings exclude display and GLES capture.

An M1 synthetic pan at 1×, 2×, 3× and 4× took 1.64, 4.87, 5.95 and 7.88 ms median compute time across seven measured samples per scale. The slowest 4× sample reached 10.07 ms. These exclude capture, compositing and presentation. Across the four scales the test checked 81,969,024 pixels, including mixed integral and fractional layouts. Nearest samples had to match exactly. Linear samples allowed one quantization level per channel against an independent CPU sampling calculation. Physical GLES and Metal capture parity remains to be tested.

The 10-second clock test scheduled 600 originals and 598 midpoints at 120 Hz. At 60 and 90 Hz it scheduled only originals. This is a simulation. Edited iOS units compiled and linked unsigned ARM64 using existing dependency objects. An isolated CMake configure checked the resource rule and plist. A clean signed device build and actual game traces remain outstanding.

## Geometry and MetalFX

The Mac probe projects known 3D geometry with model, view and perspective matrices. It supplies depth and previous-minus-current pixel displacements to MetalFX for camera and object tests. Probe timing includes a copy. The last sample in each sequence is diagnostic. Compare only within each scene. The custom path uses different fixtures and has no depth input.

Run CARA_MOTION_AUDIT=1 separately from timing tests. This private GLES audit samples vertex and index bytes, draw state, shader and uniform changes. It counts repeated or ambiguous candidates and direct framebuffer matches. It cannot recover arbitrary guest shader semantics. Inspect capture paths through render-to-texture, copies, rotation and viewport changes before trusting depth. Check transformed positions across matched draws, reject topology changes and validate depth convention and vector signs against known motion. Separate UI only after verifying pass ordering, alpha and depth behavior. Preserve the original when uncertain. No guessed camera matrices or depth reach the iOS presenter.

## Before enabling for users

1. Compare the same deterministic replay with motion off and on. Require 100% guest speed, zero skipped guest frames, identical original LCD pixels and matching guest state. Check audio drift and touch latency separately.
2. Verify GL to Metal orientation and channel order with asymmetric markers. Test camera cuts, thin geometry, fast pans, moving text, transparency and independent lower-screen updates.
3. Measure drawable presentedTime intervals and input-to-photon latency on physical A-series and M-series hardware. Close-time counters can miss in-flight callbacks. Use a trace for exact attribution. Capture sustained power, temperature and frame pacing.
4. Exercise resize, pause, resume, save restoration, backgrounding, low power, thermal pressure and drawable failure. Require immediate usable GLES fallback and no stale history. Keep this private until those checks pass.

### Permanent fallback and resource lifetime

On permanent fallback, UIKit hides the overlay and drops the displayed frame.
The next ordinary GLES presentation closes the producer pool with the original
context current. Session teardown also closes it if no further frames arrive.
The encoding queue releases its compute resources separately. Pending Metal
commands keep their source frames through completion. Warming up, pausing
and resetting history do not permanently close the pool.

At 3× the six BGRA atlases alone contain 39.55 MiB of pixel data. This is a
storage calculation. Driver caches and pending work affect actual memory use.
The host pool test covers 127 partial-allocation and outstanding-lease patterns
with duplicate cleanup under address and undefined-behavior sanitizers.
The iOS ARM64 target linked and synthetic scaling and cadence tests passed.
Physical memory recovery, fallback during recording and interruption while
GPU work is pending still need on-device validation.
