# M1 completion-policy reference: correctness passed, timing cohort closed incomplete

December 11, 2026. The shared policy lookup reduction is implemented privately and remains **default OFF**. It passed actual Mac ARM64 code generation, an isolated JIT build, and one normal-boot Metal OFF/ON correctness pair. The first timing cohort stopped before its second OFF control because the unchanged host-idle admission failed. There is **no accepted CPU gain or activation decision**, and this cohort must not be retried automatically.

## Why this candidate

The preceding full warm CPU diagnostic found 128 of 250 Metal owner-thread `_tlv_get_addr` leaf samples nearest the PICA completion-policy wrapper or WritePicaReg. OpenGL showed the same shared family in 163 of 198 samples. Mali independently found it in 51 of 65 emulated-TLS/getter samples. The source already existed on the Mali research branch; this integration reuses that algorithm rather than authoring another lookup scheme. Sample weights identify callers, not recoverable milliseconds.

The exact three-file core diff from 613a68d6 was applied onto the current Mac branch without replacing full Mali files. It resolves the same thread-local policy object's address once after BeginPicaCommandList, then passes that address through both scalar packet paths. Both original accounting points still read the live render byte, including after hooks. Invalid register handling, hook order, tick arithmetic, overflow, flags and null fallback remain intact. No render boolean is cached across callbacks.

The selected Mac algorithm and existing scalar oracle match the tested Mali source. The historical 104-case CPU proof was reused, not rerun. Begin-hook and object-reset lifetime behavior were source-reviewed rather than claimed as additional runtime oracle coverage. The old Mali timing claim remains closed and confounded by a 3-versus-5 remap path.

## Actual Mac build and correctness

A single isolated command-processor object compile and ARM64 disassembly verified one TLS address resolution after BeginPicaCommandList, the same pointer passed through header and extra packets, and live loads at both original scalar accounting points with null fallback. Existing binaries and objects were unchanged.

A fresh, normally configured build at 0bfe663a used JIT, shader JIT off, LTO/PGO off, generic ARM64 and two build jobs. Configure, Metal, OpenGL and product audit all exited zero, reaped without forced termination and left empty owned process groups. The isolated Metal binary is 30d534c686ceebdd3202350ace3de532c52694b74e8423f6a92bca0465c7c494; OpenGL is 0cff4c8850f56b4ae1de477c4a8757822708ae98a090072d9f18e5120651920b. Normal CMake source/save fingerprints were preserved; no foreign save-state loading or compatibility bypass was used.

One actual Metal OFF and ON run each passed at fixed guest CPU 100%, all four timers, SDL sound, 1x, 100% speed cap and frame skip off. Normal boot covered the smoky title, introduction and Gadd lab, not traversal of the mansion Gate. The log positively recorded the actual pointer branch as false/true. All 3001 shared state/work records, four selected both-LCD captures and persistent files matched. Reads, texture uploads and bytes-only transfer vectors matched: 3,114,508 read ranges, 21,441,703,910 read bytes, 43,435 texture uploads, 94,568,960 upload bytes, and 17,391 linear-only transfers. Witness failures were zero. No vertex, draw or transfer work was skipped. All owned processes closed normally and original user data stayed unchanged.

This is within-renderer selected parity. The retained lower-LCD clear color differs between Metal (maroon) and OpenGL (black); this work does not establish cross-renderer exact pixels, animated lower-screen correctness, complete VRAM parity or audio listening quality.

## First timing cohort: incomplete, no retry

The prospective sequence was G1 OpenGL OFF, O1 Metal OFF, S1/S2 Metal ON, O2 Metal OFF, G2 OpenGL OFF. Every case required full previous-case correctness and two consecutive five-second host-idle samples of at least 85%, with at most six probes. The policy was the only candidate toggle. Packing, verified cache/pacing and bytes-only transfer remained on in every Metal cell.

G1, O1, S1 and S2 ran once and passed full work/state/screens/files/cleanup gates. O2 failed all six host-idle probes before native launch. G2 never started. Missing controls prevent computing OFF drift or passing the predeclared CPU/support/tail/queue gates. The raw completed observations below are descriptive, not an isolated performance result.

| Warm refreshes 2401–2800 | Process CPU ms/ref | Owner CPU ms/ref | Mean ms | p99 ms | Worst ms / refresh |
| --- | ---: | ---: | ---: | ---: | ---: |
| G1 OpenGL OFF | 16.077483 | 9.000286 | 16.607571 | 17.369083 | 17.940958 / 2508 |
| O1 Metal OFF | 17.463395 | 13.285069 | 16.663587 | 16.841959 | 18.677375 / 2526 |
| S1 Metal ON | 17.462743 | 13.243291 | 16.663893 | 17.526708 | 17.946709 / 2585 |
| S2 Metal ON | 17.500440 | 13.285676 | 16.665246 | 17.094500 | 17.723584 / 2526 |

Retired instructions fell from 123.671M/ref in O1 to 120.923M and 120.897M in S1/S2, about 2.2%. Process CPU and cycles stayed effectively flat. Fewer instructions did not establish a speed improvement. No partial cohort was promoted to PASS, and no defaults changed.

The completed cells also expose the next diagnostic lead: Metal OFF used 4.066 ms/ref of process kernel CPU versus 1.987 ms/ref for OpenGL, an excess of about 2.079 ms. Metal user CPU was about 0.693 ms lower, leaving about 1.386 ms total process CPU excess. These are descriptive counters from an incomplete cohort, not causal allocation/submission timings. Existing warm kernel stacks can classify callers offline without another hardware run.

OpenGL policy OFF is a practical baseline, not a claim that both APIs have received every common CPU optimization. OpenGL may benefit from the shared option too. No API-superiority claim follows from this incomplete sequence.

## Evidence and closure

The accompanying experiment archive preserves exact source/build/codegen/correctness/comparison plans, source-ready bindings, release records, gates, selected result summaries and all failed preparation attempts. Raw native/process/trace files remain in the private artifact directory referenced by the manifests; published summaries retain their original SHA-256. ROMs, save bytes, raw LCD images, compiled products and user-data inventories are excluded from Git.

Installed apps, public GL/GLES defaults and original data were unchanged. The cohort is closed incomplete with no automatic retry. Future work should target the identified kernel caller family only after actual stack attribution, rather than reopening failed pools or equating instruction reduction with CPU savings.
