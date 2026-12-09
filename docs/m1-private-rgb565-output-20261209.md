# M1 Private RGB565 output experiment, 2026-12-09

Status: default OFF, component passed; gameplay and performance unverified.
Based on main 7aea713e. This is a distinct experiment from the closed draw/display
composite and buffer pools. Those routes remain off.

The retained direct AllocateBytes scope was approximately 0.094 ms per refresh.
That scope cannot explain the complete Metal/OpenGL CPU gap: deferred allocation,
mapping and destruction may occur elsewhere. This experiment tests whether a
fresh GPU-only output avoids CPU-visible backing costs. It does not claim that
Private storage must be faster on unified memory.

Only dense, completely written, unscaled RGB565 raw display outputs at 1x are
eligible. CARA_METAL_PRIVATE_RGB565_OUTPUT=1 opts in; otherwise the original
Shared allocator and publication remain unchanged. All buffers retain tracked
hazards and normal reference retention. There is no buffer pool or overwrite.
The original kernel, dispatch, source resolution, command commit, queue tracking,
predecessors, write seals, authority publication, invalidation and write notice
remain intact. CPU reads use the existing MetalSurfaceWriter completion checks,
then the closed Private exporter. No permanent CPU mirror or stale-RAM fallback.

The exporter retains the producer and buffer, checks exact queue/resource/generation,
requires successful completion, copies an aligned enclosing span into fresh Shared
scratch, waits/checks that readback, then copies only the requested bytes.
macOS buffer blit offsets and sizes must be multiples of four:
[Apple buffer blit reference](https://developer.apple.com/documentation/metal/mtlblitcommandencoder/copy%28from%3Asourceoffset%3Ato%3Adestinationoffset%3Asize%3A%29?language=objc).
The enclosing span cannot leave the completely initialized backing.

Actual Apple M1 component test: nine positive checks and seventeen rejection
checks passed with Metal API validation enabled. Includes exact partial/unaligned
reads, retained backing, queue/resource/generation/range rejection and a real
pending producer. One compile (1.599 s), one test (0.530 s), both exit 0/reaped;
seven proper-host both-installed-app quiet checks, cleanup empty. This proves the
helper behavior, not full writer failure injection, gameplay or a speed gain.
Receipts: workspace outputs/cara-m1-private-byte-output-20261209/component-attempt-1.

CARA_METAL_PRIVATE_RGB565_WITNESS=1 adds diagnostic incidence counts only:
eligible/selected outputs, selected bytes, actual exporter calls/bytes/failures.
No clocks, GPU queries or extra GPU work. Disable witness for performance runs.

Required next gates: exact-source private JIT build; same-binary OFF/ON normal-boot
Luigi correctness with nonzero admission and both LCDs/guest ticks/full workload
and user-data parity; then a reviewed OpenGL-bracketed CPU/tail comparison at
100% guest CPU, frame skip off, sound and pacing on. Reject a result explained by
OFF drift, increased readback/wait costs or regressions. No public/default change.
