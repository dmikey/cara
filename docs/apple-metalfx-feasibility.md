# MetalFX display experiments

MetalFX is a possible presentation tool for Cara's private native Metal renderer. It does not replace PICA200 emulation, make guest frames faster, or upscale guest textures in place. Public iOS still selects GLES. Do not expose a frame-generation control until the scene checks below pass.

## What the installed SDK and M1 prove

Xcode 27.3's MetalFX headers expose `MTLFXSpatialScalerDescriptor`, `MTLFXTemporalScalerDescriptor`, and `MTLFXFrameInterpolatorDescriptor`. The frame interpolator is available from macOS/iOS 26.0; code must check OS availability and `supportsDevice:` at runtime. The standalone [capability probe](../tools/apple_metalfx_capabilities.mm) builds with:

```sh
xcrun clang++ -fobjc-arc -mmacosx-version-min=15.0 \
  -framework Foundation -framework Metal -framework MetalFX \
  tools/apple_metalfx_capabilities.mm -o /tmp/cara-metalfx-capabilities
/tmp/cara-metalfx-capabilities
```

On this macOS 27.3 M1, the spatial scaler, temporal scaler and frame interpolator reported support. A 400×240 frame-interpolator object was created. One synthetic stationary-frame encode completed, and the center BGRA pixel stayed `12,34,56,255`. The probe used explicit previous/current color, 32-bit float depth, two-channel half-float zero motion, and a private output texture. This proves the API path and a trivial static image only. It is not a Luigi or other game result, a performance comparison, or evidence that zero motion is suitable for gameplay. M4 and iPhone support have not been queried in this experiment.

## Cara integration boundary

The native Metal LCD composer currently resolves each upper and lower LCD image, then draws both directly into the `CAMetalLayer` drawable in `pica_metal_lcd_compose.mm` and `pica_metal_lcd_native.mm`. Its inputs are color images or solid colors. There is no display-frame motion texture, matching display-depth texture, or camera history for the final image. Many 3DS games also combine rendered geometry, blits, videos and interface elements before LCD presentation.

MetalFX frame interpolation requires current and previous color, depth, motion, output, frame timing and history reset. The motion vectors and depth must describe the **final visible image**, including transfer and compositing order. An all-zero motion texture is valid for the static probe but would be false for gameplay. A PICA depth buffer from an earlier render target is not automatically the depth of the final LCD. The upper and touch screens have independent content and can change at different times; the lower screen must remain readable and touch coordinates must remain tied to real guest frames.

A safe private path should:

1. Keep the existing real guest refresh and input/touch path intact. Generate at most an extra presentation between two completed real frames. Report guest FPS separately from presented FPS.
2. Produce final per-screen color, depth and motion on GPU, with exact ownership and copy ordering. Put HUD and touch UI in the separate UI texture or composite them after interpolation.
3. Reset history on scene cuts, save-state loads, display-transfer format changes, screen swaps, geometry/layout changes, menu overlays and app suspension. Do not interpolate across those boundaries.
4. Gate at runtime on OS, device and successfully created MetalFX objects. Preserve the current presentation path as the fallback. Do not route GLES through a readback to obtain MetalFX inputs.
5. Compare native 4× rendering, lower-resolution MetalFX spatial scaling and interpolation separately on physical hardware. Include cold setup, GPU completion, whole-refresh p50/p99/worst, input latency, thermals, memory, both LCD images and gameplay transitions. Reject a mode that adds a hitch or damages text/effects.

The first practical experiment is MetalFX **spatial scaling** on a private Metal-only LCD intermediate, applied to each panel before composing the sharp UI. It needs one additional GPU image and command; measure whether it actually saves GPU work relative to Cara's native 2×–4× path. Frame interpolation follows only after Cara can provide correct final-image motion and depth. Neither mode is ready for the public settings menu from the evidence above.

## Isolated M1 spatial comparison

The [private spatial probe](../tools/apple_metalfx_spatial_probe.mm) feeds a synthetic 240×400 rotated upper-LCD texture to MetalFX spatial scaling and to the exact `ExpandPicaLCD` nearest-expansion kernel used by Cara's native Metal LCD path. It does not include scanout decoding, final composition, drawable presentation or guest execution. Both paths use precreated outputs and alternate order across 40 measured command buffers each, after eight warmups. The GPU command-buffer duration is used when available. Rebuild and run with the same `clang++` command above, substituting the probe filename and output.

| M1 macOS 27.3 | MetalFX p50 / p99 (ms) | Current nearest p50 / p99 (ms) | Different output pixels |
| --- | ---: | ---: | ---: |
| 2×, first run | 0.325 / 0.431 | 0.117 / 0.584 | 253,127 / 384,000 |
| 2×, repeat | 0.329 / 1.250 | 0.116 / 0.118 | 253,127 / 384,000 |
| 4×, first run | 1.105 / 1.783 | 0.447 / 1.218 | 893,211 / 1,536,000 |
| 4×, repeat | 0.874 / 1.134 | 0.348 / 0.447 | 893,211 / 1,536,000 |

Different pixels are expected because the two methods filter differently. They are not evidence that either is visually preferable in a game. The isolated stage is slower at the median with MetalFX here; the p99s vary. There is no proof of full-frame savings, and MetalFX spatial scaling must not silently replace Cara's exact native/lossless mode. An opt-in game test would need to compare lower-resolution PICA rendering plus MetalFX against native 2×/4× rendering, inspect both LCDs, and count the added composition and presentation work.
