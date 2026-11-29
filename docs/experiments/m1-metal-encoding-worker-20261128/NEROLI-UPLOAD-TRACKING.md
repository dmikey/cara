# Neroli lead: CPU-written Metal upload resources

## Scope and audited dependency contract

Private candidate source e4155e0, based on bb81b61. The existing `CARA_METAL_UNTRACKED_UPLOAD_SOURCES` opt-in is the sole experimental variable. New source only observes the actual Metal resource hazard-tracking mode after allocations and appends diagnostic counters; it changes no GPU operation, shader, guest setting, queue depth, clock or page reuse algorithm. No Neroli source was copied. Its shared upload stream and completion-watch model motivated this isolated test.

Immutable vertex/index buffer-backed textures are CPU-written before command submission and then shader-read only. GPU commands retain the resources; cache eviction does not mutate their bytes. Upload arena ranges advance within a page leased to one command, and an in-flight page cannot be reused until its original command completes successfully. Uncommitted cancellation and failed command checks remain intact. These resources are not used as GPU write destinations. GPU-written computed outputs, render attachments, display/transfer destinations and readback ownership remain unchanged. No fence is removed from a GPU producer/consumer dependency.

Unlike the broader upstream stream-buffer policy, this test does not enable write-combined memory: Cara compares cached uniform bytes directly from the active CPU-mapped upload page. Write-combined storage could make those reads more expensive. Preserve default CPU cache mode while isolating hazard tracking.

## Activation and selected correctness

One 3000-refresh normal-boot Luigi replay at JIT, CLK100%, all guest cores/timers, SDL sound, 1x, frame skip off and pacing on passed the actual resource-mode checks: 43,443 buffers and 43,435 texture views reported untracked mode. The original byte validation, GPU reference and actual vertex/quaternion work remain. Selected both LCD captures, guest state, draw/transfer/fill counts and guest files matched the frozen same-renderer reference. No installed app, public default or mobile device changed.

This instrumented activation is not a speed result. A separate one-bracket GL/MetalOFF/ON/ON/OFF/GL measurement completed, with all Metal cases at the same foreground priority, exact-boundary own-task CPU/instruction counters and per-draw timing off. Retained CPU vertex images, worker encoding, new vertex binding reuse and publication dedup stay off throughout. A successful result requires both ON cases to clear repeat drift, with full work/correctness gates before every next case. No retry or policy relaxation.

Raw source/readiness/build/activation/timing receipts remain under `/Volumes/Fast/CaraBuild/cara-m1-metal-results-20261127.noindex/`. The adjacent summary binds the activation receipt. This is selected-output verification, not whole-library correctness or a proof of all RAM/VRAM.

## Next shader-generation lead, not part of this experiment

Cara's current native vertex source still uses the shared GLSL generator and parser/intermediate conversion. Neroli's direct MSL generator is therefore a genuinely different architecture for cold translation. Its boolean specialization also has a concrete mapping: Cara's GLSL decompiler emits `uniforms.b[index]` for PICA boolean flow control, while the general native vertex source key does not currently include the dynamic boolean values (the old private PC230 path has its own narrow policy guard). A general specialization would need to track all tested booleans, include the masked current values in source/pipeline identity and validate every captured draw against that key. Both the original reference and actual vertex program must receive the same specialization. Preserve complete program/swizzle comparisons, exact float semantics, loop/control flow and fallback behavior; do not import the upstream CPU fallback, skipped draws or reduced precision. Measure additional variants and cold compilation separately from warm GPU/CPU timing. This paragraph is source analysis only: no generalized specialization, direct MSL port or new shader benchmark has run.

The terminal activation capture was visually reviewed alongside exact selected same-renderer LCD comparisons. It shows Gadd's laboratory and the expected lower-panel background. This normal-boot replay is not a mansion Gate/fog transition proof.

## Completed result: no promotion

| Case | Refresh mean ms | p99 ms | Total process CPU ms/ref | Retired instructions/ref |
| --- | ---: | ---: | ---: | ---: |
| gl-first | 16.606 | 17.230 | 16.159 | 113,068,493 |
| metal-off-1 | 23.328 | 33.280 | 22.321 | 138,168,696 |
| metal-on-1 | 19.044 | 30.233 | 21.885 | 136,594,431 |
| metal-on-2 | 19.695 | 24.713 | 24.595 | 135,072,815 |
| metal-off-2 | 19.516 | 26.421 | 23.849 | 135,176,584 |
| gl-final | 18.115 | 35.940 | 22.593 | 114,127,492 |

All six cases passed exact selected same-renderer both-screen/state/work/file checks and clean owned cleanup. Neither both ON timings nor instructions cleared both controls and repeat drift. The option remains off. OpenGL controls retired113.07M/114.13M instructions per refresh versus Metal135.07M..138.17M, confirming substantial extra CPU work beyond scheduling differences. The final GL control also slowed, with a lower performance-core CPU fraction; preserve that result and do not describe all controls as quiet. No retry of this unchanged policy is justified by this bracket.
