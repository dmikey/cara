# Gadd stable framebuffer: read-only color retention

Status: private, source reviewed; not compiled or executed at authoring. Default OFF. Distinct from the closed fixed depth-only FBO, which reduced calls but worsened whole-workload timing. No speedup claimed.

## Evidence and hypothesis

The retained T1 attachment trace contains 18 Draw-site color detaches and 15 color reattachments per refresh. The separate fixed depth-only FBO failed its quiet gate. This candidate keeps the existing regular FBO, never creates or switches an FBO, and only retains its current color allocation during a depth-only draw whose color masks are all false. Guest color ownership remains absent. Every shader, draw, reference quaternion evaluation, transfer, depth/stencil effect, error check, and guest tick remains required.

## Safety contract

Android Atlas GLES only, default OFF via `retain_readonly_color` / `CARA_GLES_RETAIN_READONLY_COLOR=1`. Requires acceleration, actual registered 1x D24S8 depth/stencil surface, no intended color surface and all color masks false. Reject shadow, nearest borrowing, software batching, command queue, copy-observer, and either alternate-FBO experiment. Reuse only the exact live registered noncustom RGBA8 Color allocation recorded on the regular FBO, with matching texture handle and dimensions, and dimensions at least the actual depth allocation. Holding a strong Surface reference through Draw prevents texture-name recycling.

Reject any retained-color handle in the three desired PICA texture units, cube or LUT bindings, and reject all active shadow image bindings. GLES feedback is undefined even if color writes are disabled: see OpenGL ES 3.0.6 section 4.4.3.1, https://registry.khronos.org/OpenGL/specs/es/3.0/es_spec_3.0.pdf . Current framebuffer-fetch generator branches are commented out. Private vertex/index samplers 7/8 and feedback sampler 9 use separate owning OGLTexture objects, never CachedSurface textures; no texture-view alias exists in this ES3 path. Their bindings may be established after FBO selection, so the guarantee is allocation ownership, not a stale snapshot of those bindings.

Guest intervals and actual host backing spans must be disjoint, nonempty, contained in MemoryRef backing, and contiguous through their mapped final byte. Overflow rejects. No guest bytes are read, copied, synchronized or reclassified by the test. Existing weak identity and expired-attachment checks remain. Actual attachment bookkeeping records the retained allocation, while logical color_surface and all downstream ownership publication remain unchanged. All unsupported cases use the original detach path. No new GL getters, fences, readbacks, or clock calls.

## Exact execution gate

Build both Android backends once, inspect the exact Atlas native policy marker and natural engine fingerprint, sign with the existing private debug identity, and update only org.cara.emu.debug. Preserve all prior data and results. Create one genuine same-engine normal-boot Gadd slot; never rewrite a state header.

One U0 OFF then U1 ON 721-refresh correctness pair from the same immutable seed/cache, JIT at fixed100%, 1x, sound, Performance, AFS OFF. Four selected LCD/compositor captures at120/240/480/720 must be raw-byte and metadata/tick exact; guest file manifests and all original workload counters must match. Original GL error and native cleanup checks remain. Require nonzero retained-count coverage and no unknown scope; otherwise close without weakening guards or retrying.

Only after full pair PASS: W1 OFF, V1 ON, V2 ON, W2 OFF quiet, each once, stop at first failure. Sourcecapture, attachment trace, category/per-draw clocks, proof readbacks and external observers OFF. v2 small-chunk exporter must produce all600 scored frames121..720 and exactly two owner CPU reads. Same strict physical bounds, native lifetime/process CPU and p99/worst guards as closed depth-only plan. Both ON cases must beat both OFF in owner CPU beyond OFF drift and must not move cost into wall, tail, native duration or process lifetime CPU. Driver cache warmth unknown. No 10ms promise and no instrumented-span-only adoption.

No public app, default, cache identity bypass, draw skipping, GL check suppression, guest CPU reduction, or renderer migration. Keep the independent context-destruction repair. Preserve failures and do not rerun closed candidate suites.
