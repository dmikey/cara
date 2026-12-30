# Scaled guest-texture upload filter: private iOS comparison

## Observation and source comparison

Azahar [PR #2554](https://github.com/azahar-emu/azahar/pull/2554/commits/ca72f68763f6bcdf7b5e14b4cab0b54e89910d77) reports that nearest internal surface scaling fixed blurry intentionally low-resolution textures and borders above 1×. Its change is separate from game texture sampler selection. Cara currently uses linear filtering for scaled color blits in `gl_rasterizer_cache.cpp`, with nearest for same-size GLES copies. This is an image-correctness hypothesis, not a measured Cara speed gain. Azahar's GPLv3+ source was not copied.

## Pixel intent of Cara's paths

- Same-size GLES surface copy: exact byte-position mapping; Cara already uses nearest.
- Original guest RAM texture uploaded to a scaled cached surface: expansion of guest texels. Linear interpolates new colors between original texels. Nearest preserves original values and may improve pixel-art and glyph borders. The private candidate changes only this class when enabled.
- Custom high-resolution texture pack upload: its source and destination may have different scales and actual resampling can be intended. Unchanged.
- High-resolution rendered surface read back to guest RAM: downsampling is guest-visible, and nearest can alias. Unchanged.
- Rendered-surface display or texture copy: may preserve a scaled image or perform a guest-requested transform. Unchanged.
- Mipmap-level and cube-face copies: separate direct blits, possibly resampling. Unchanged.
- Depth/stencil copies: never use linear color filtering. Unchanged.

The opt-in `CARA_IOS_NEAREST_GUEST_UPLOAD=1` is evaluated once; default shader and filter behavior is unchanged. It adds no render pass or target. It is only applied when the upload source is the original guest texture, not a custom texture replacement. The source-only diff is not a gameplay validation.

## Required device proof before adoption

At 2× and 4×, compare env off/on with identical guest ticks/draws, same local shader cache, and the same scene in Luigi plus a render-to-texture-heavy title. Capture both LCDs at matching refreshes and compare whole-refresh p50/p99/worst, GL errors, upload/copy waits, and process footprint. Verify exact RGB pixels where original texels should remain unblended and examine any guest-visible copies or scene transitions for changes. Repeat on a smaller iPhone and measure thermal state/unplugged drain before making this default. The current QA recording comparison is 1× and does not validate this filter.

## Verification so far

The edited `gl_rasterizer_cache.cpp` passed a targeted iOS GLES arm64 AppleClang compile using Cara's existing iOS build flags, and `git diff --check` passed. This is compile validation only; no 2×/4× device pixels or frame timings have been collected for the candidate. The filter remains off unless the private environment flag is set.
