# Gadd attachment dependencies: capability-aware correction

Private, source-reviewed only; default OFF. No performance result. This is a reviewed correction to a demonstrated false dependency in the first retention guard, not a blind retry of the failed depth-only FBO. The original guarded-retention trial remains closed with zero activation, and its policy stays OFF. NoOp source candidate also closes at zero actual NoOp incidence; none of its replay or ON cases ran.

## New evidence

Build48134704510 passed both Android backends. One genuine normal boot to stationary Gadd produced split attribution:20 masked-color draws/ref, all alphaAlways, two lit/ref, zero logic-op NoOp. Recorded desired PICA sampler0/1/2, cube and LUT aliases against the existing color attachment were zero. Nonzero shadow-image fields were present on every masked draw. This corrects the earlier aggregate label; it did not prove actual color sampling.

The only GL image binding calls in the shared GLES renderer are in gl_state.cpp and guarded by AllowShadow. The post-draw clearing of desired image names in gl_rasterizer.cpp is guarded by that same capability. Thus names can remain nonzero without any active image binding when AllowShadow is false. That flag is established by the rasterizer at construction from capabilities/settings; the correction explicitly checks it at the actual draw. No active-image case is relaxed.

## Narrow correction

Separate exact-1 option `retain_color_no_images` / `CARA_GLES_RETAIN_COLOR_NO_IMAGES`. Requires legacy retention OFF, alternate FBO policies OFF, and AllowShadow FALSE in addition to every original acceleration, normal D24S8/RGBA8 surface, full size, identity, lifetime, physical interval/backing-span, no-shadow/borrow/software-batch/queue/copy-observer condition. Keep all desired PICA/cube/LUT sampler-alias checks. Reject all image-enabled contexts regardless of their names. Only ignore stale desired image fields when the existing state layer itself guarantees it cannot bind them.

No shader, vertex, reference/quaternion, draw, discard/depth/stencil, LUT upload, guest timing, error check or ownership publication changes. No new FBO/texture, getter or fence. Hold only the actual prior color Surface through Draw, leave logical guest color ownership absent. Emit one first-activation marker including allow_shadow=0. Original legacy behavior remains available only for reproducing its retained source, never rerun here.

## One gated execution

Build both backends once and verify native/source hashes and source contracts; sign/install task-only debug package, preserve own prior data, acquire one genuine same-engine Gadd state. Do not access original protected app trees.

Z0 OFF then Z1 ON once,721 refreshes, immutable same seed/cache, JIT fixed100%,1x,sound,Performance,AFS OFF. Gate Z1 on complete Z0 baseline. Require four selected raw both-panel captures/metadata/ticks120/240/480/720 exact, every original logged required work/count vector (including compile count), guest files, no GL errors, normal native thread return, clean context lifetime, positive retained count and actual capability marker. Zero activation or any failure closes route; no guard loosening or automatic native retry.

Only full pair PASS permits F1 OFF/M1 ON/M2 ON/F2 OFF quiet, each once and next only on previous full measurement gate. Exact600 samples121..720 from v2 export; two owner CPU clock reads, no per-draw/category clocks, captures or external observers. Both ON CPU and wall improvements must exceed OFF drift; p99/worst/native-duration/process-lifetime CPU guards unchanged. Preserve full metrics and cache warmth limitations. Keep default OFF unless qualification and isolated integration review pass. 10ms remains a goal, not a promise.
