# Current-main RG Slide Gadd profile, December 7

Base main: `f95a020508ce27329b95ae3c2b62015ef3bf41ea`. GitHub Android run `47982496743` built both backends successfully. The physical Slide used the Atlas APK, SHA256 `dff33911dba5d33597379edfc61d179211769c1695d2d03034ea8b382b019a28`, as the separate `org.cara.emu.debug` app. Main and both older private packages/data were preserved.

The retained state `2c7d825c...` has engine `d9343d30...`, incompatible with current main `03f4d5be...`. No header or loader checks were bypassed. A normal boot from cloned in-game save data reached the same “Where to, Luigi?” conversation and produced a new genuine JIT state: `f5893e6f138ff0addb1580d88bfc69cb322d6559025f9fc76b045c8eeb93de45`. This is the same scene, not the same old archive or exact old guest execution state.

## Preliminary physical observation

JIT, Performance Mode, fixed CLK100%, 1×, speed cap100%, Adaptive Frame Skip off. Activation confirms UBO, layout, raster-state and packed-fetch reuse on. Both visible LCD panels were checked. Native diagnostic captures are retained too; FlipPixels swaps R/B, so their historical RGBA metadata should not be interpreted as proof of displayed channel order. Byte parity comparisons must use the same capture implementation.

Twenty-four 120-refresh windows ending7441–10201 in the stationary conversation had median window p50 **33.9ms**, average graphics-category thread CPU **21.4861ms/refresh**, guest JIT execution **5.7053ms**, draw submission **5.1883ms elapsed**, and state setup **3.1766ms elapsed**. These nested spans must not be added. This was a normal-boot diagnostic observation, not a matched optimization result, overall p99 calculation, or complete correctness gate. Cold startup remains separately retained. The test process was force-stopped after preserving the new state; graceful full-run parity is not claimed.

An eight-second emulation-thread cpu-clock:u capture recorded1407 samples, zero lost. Self samples: Mali GLES driver35.11%, main26.94%, Bionic21.46%, unknown14.85%, VDSO1.49%, GLES loader0.14%. Inclusive API contexts: DrawElements9.81%, DrawArrays6.33%, FramebufferTexture2D8.46%; memcmp7.89%, memcpy4.12%, memset3.98% self. Symbols for Cara were stripped in the stock artifact, so unresolved addresses are not assigned guessed source functions. Sampling and diagnostic clocks affect this observation.

A separate ten-second hardware-counter observation reported23,999,102,801 cycles,14,622,940,414 instructions,7,138,730,188 frontend-stalled cycles,11,854,992,280 backend-stalled cycles, and183,326,599/5,593,175,761 generic cache misses/references. Both groups reported100% scheduled. Stall events can overlap and these generic cache events do not establish DRAM bandwidth, GPU saturation, or exclusive graphics causality. Average running CPU clock was2.680GHz. The GPU devfreq directory exists but shell reads of frequency and load are denied; thermal HAL exposes no real temperatures. No live GPU utilization is claimed.

## Next diagnostic

This branch retains all20 original rasterizer framebuffer attachment calls with exact arguments/order. New counts distinguish color, combined depth/stencil, depth-only and stencil calls. Existing1/64 CPU sampling gains an attachment bucket, with all-call elapsed time separately retained. Samples are not multiplied to manufacture total CPU. The previously reviewed78-check StateApply CPU accounting helper is reused unchanged except a self-contained include. Its three outer methods preserve every original force predicate, GL call, snapshot and early return. No closed fixture suite was repeated. Runtime must reject poisoned/foreign/failed-clock rows.

An explicit private slot/stop configuration supplies a finite replay using the ordinary checked loader. The diagnostic engine has a new natural fingerprint, so its checkpoint must be acquired normally. Neither old state is relabeled. No renderer optimization or public default is changed by this diagnostic, and no new speed gain is claimed. Unstripped symbols are retained by the private workflow for source attribution.

Local raw evidence: `outputs/cara-slide-main-profile-20261208/`, including original failed command-option attempts. The first record command failed before recording because run-as could not set the perf sampling property; the ordinary --app invocation subsequently recorded once successfully. Unsupported report flags were corrected against the same retained perf.data, without another recording.

## First bounded state replay failed before timing

The diagnostic build passed both Android jobs (`47987304057`), and its unstripped .text and ELF build ID exactly match the APK library. Its normal-boot state is `59dbff759c180b3f598586b3428c1e5ca6d7ff0618c8c2c11f8f175e2bb1a2ab`, natural engine `1da554c28ac8a6cf3ac455d061227bad0d86b35ca54456ab30d0886d6bf02830`, backend2, payload digest verified. The original retained states/caches remain unchanged.

Normal-boot Gadd rows have valid owner/clock/force closure: full Apply675calls/refresh, partial Apply417calls/refresh in one representative window, zero forced invalidations and zero accepted narrow-blit calls. Full/partial inclusive CPU was approximately0.960/0.957ms per refresh with all diagnostic overhead retained. The observed attachment calls were42 color calls per refresh and zero depth, combined depth/stencil or stencil calls. Aggregate attachment elapsed was3.008ms/ref in that window. A proposed stencil shortcut therefore has no eligible work here and was not implemented or tested.

D1's ordinary checked loader reported success at frame0, but no post-load120-refresh window appeared. The native thread returned and EmulationActivity finished. The crash buffer was empty; the PID log instead shows a leaked error dialog and a later no-current-EGL-context message during cleanup. That later EGL message alone is not established as the initiating failure. No CPU or GPU observer was started by D1. Its timeout, original logs and complete receipt remain retained; it is invalid for timing/parity and was not retried. An earlier hardware collection ran only after the acquisition lease had closed the app; that CSV is idle-only and is not used as Gadd evidence.

The next change logs the existing RunLoop result/details and keeps native errors visible until acknowledged, correcting the observed Activity/dialog lifetime race. It changes only Android frontend/JNI files; the engine fingerprint inputs remain byte-identical to the successfully built diagnostic. No state compatibility checks or guest behavior are changed. A further run must establish the initiating failure before any performance claim or adoption.


## Follow-up completed

See [the December8 physical attribution and fixed-FBO outcome](gadd-driver-pressure-20261208.md). D1 was a capture-directory ownership failure, corrected nondestructively before the successful D2 replay. GPU hardware intervals were recovered despite denied devfreq sysfs. The one fixed-FBO correctness pair passed; its quiet bracket stopped at O1 because Android truncated sample export. Candidate remains OFF; no speed gain established.
