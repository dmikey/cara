# M1 warm ownership-query profiling and rejected graph reuse

Status: correctness PASS, performance FAIL. Keep the new query optimization OFF.
Upload packing and the previously validated 24-contract cache remain ON in the
private profile. The rejected fragment cache remains OFF. Public defaults,
installed apps and user data are unchanged. This work does not claim Metal beats
OpenGL or that fewer instructions automatically provide CPU headroom.

## Locate the warm work before changing checks

Two distinct first diagnostics, rather than another quiet cache comparison,
measured the dependency path. Source `48231cb7` split retirement, ticket polls,
tracking, predecessor construction, proof sealing, authority publication and
ownership queries. Source `dc276303` then split query Covers/Status/append and
counted existing self-bound native dependency graphs after the complete original
validation loop. Both completed the identical guest workload and selected both
LCD checks against the retained same-renderer control.

Warm diagnostic interval 2401-2856, host elapsed milliseconds per refresh:

| Scope | Calls/ref | Host ms/ref |
| --- | ---: | ---: |
| Retirement | 6287.50 | 0.455 |
| Ticket polls, included in retirement | 6202.61 | 0.185 |
| Track submission | 42.86 | 0.022 |
| Construct predecessor snapshot | 54.82 | 0.031 |
| Seal native writes | 53.82 | 0.056 |
| Publish authority | 53.82 | 0.654 |
| Ownership queries | 2488.91 | 0.728 |

Do not add overlapping scopes. Fine instrumentation itself costs CPU. Retired
command GPU interval sums are overlapping intervals, not GPU utilization. The
large polling count did not establish polling as the largest removable cost.

The next detailed diagnostic measured 2642.36 node checks per refresh. Status
inspection occupied 0.433 ms/ref, Covers 0.071 and append 0.085, including their
fine clock overhead. About 2.99 large queries/ref carried a count-only bound of
2578.89 redundant status calls/ref if the same sealed graph were checked before
and after all range checks. This count was a candidate-selection signal, not a
measured CPU saving or an independent correctness proof.

## Isolated candidate and proof boundary

Measured candidate source `17fd6d72ef22ab87b820498799c783c1401088dc` adds default-OFF
`CARA_METAL_REUSE_QUERY_PROOF_GRAPHS`. It reuses the SAME nonvirtual, self-bound,
queue-minted native dependency certificates and root collector already used by
Publish. MetalSurfaceWriter is final; its Status depends on the exact command,
predecessor snapshot and validation receipt represented by that graph. Every
original per-piece Covers check remains. Every admitted graph is checked before
AND after those range checks. Nothing certifies completion early, caches current
ownership, skips a guest read/export wait, drops a predecessor/error check or
changes returned ranges, order or strong writer leases.

Admission requires all native seals, one queue, at most 32 graphs and enough
pieces to save calls after the two graph checks. Any generic writer, mixed queue,
unknown proof, overflow or small query takes the complete original loop.
`CARA_METAL_VERIFY_QUERY_PROOF_GRAPHS=1` additionally executes the old complete
query and compares every interval and writer identity. Oracle overhead is excluded
from timing comparisons.

The actual M1 query component compiled once and ran OFF then ON under Metal API
validation. It used authored compute copies, not an authored game draw. It checked
a 64-stripe pending producer behind a bounded-release event, exact copied bytes
and RAM gaps, partial guest invalidation, actual activation, the complete-query
oracle, generic per-node validation counts, failed generic writer rejection,
invalid ranges and empty ranges. The generic callback path retained all four
Covers and Status calls. This is not exhaustive physical GPU fault injection.
The committed C++ test is byte-identical to the executed fixture; its portable
Python dispatcher was adapted from the executed local Ninja-link wrapper and
AST-checked, without another fixture run.

The subsequent one actual Luigi oracle replay checked all **244771 reused
queries**, with zero mismatches. Its optimization counters recorded 8423084 status
calls avoided by the candidate path; the oracle deliberately performed the old
checks too, so that diagnostic does NOT claim a total-call or time saving.
Current observations remained 3114508 ranges and 21441703910 bytes, with 43435
input uploads and 94568960 payload bytes. All 3001 state/work rows, persistent
bytes and selected both-LCD captures matched the retained Metal control.

## One quiet bracket; rejection retained

Sequence G1 OpenGL, O1 Metal OFF, S1 ON, S2 ON, O2 OFF, G2 OpenGL. JIT, fixed guest
CLK100%, all four timers, SDL sound, 1x, pacing100 and frame skip OFF throughout.
Packing and cache24 remained ON; fragment reuse stayed OFF. Fine profiling, query
oracle, witness and Metal API debug-layer instrumentation were OFF; ordinary
runtime checks remained. Local shader caches were fresh per case; private driver
warmth is unknown. The normalboot3000/nineteen-A workload covers title, intro and
Gadd lab, not a full mansion Gate traversal.

Warm 2401-2800, milliseconds per refresh:

| Case | Process CPU | Owner CPU | Mean | p99 | Worst | Slowest120 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| G1 | 16.897 | 9.420 | 16.606 | 17.229 | 17.291 | 16.676 |
| O1 | 18.649 | 14.046 | 16.874 | 18.101 | 18.369 | 16.940 |
| S1 | 19.225 | 14.240 | 17.123 | 18.608 | 19.403 | 17.427 |
| S2 | 18.727 | 13.931 | 16.989 | 18.472 | 19.920 | 17.200 |
| O2 | 18.681 | 14.022 | 16.742 | 18.039 | 19.457 | 16.880 |
| G2 | 16.744 | 9.267 | 16.606 | 17.478 | 21.156 | 16.682 |

Controls used18.649/18.681 ms processCPU/ref, versus19.225/18.727 ON. OFF drift was
0.032928 ms; primary gain and native-wall/lifetime-CPU support failed. Main, late
and whole-run regression guards also failed. All six native processes nevertheless
exited zero and reaped unforced with empty owned groups; required work/state/files
and selected both LCDs passed within renderer. Both sampled queue and upload waits
were zero in all four Metal arms, each covering360 accepted samples. No cost shift
is visible at those sites, but this is not an all-driver/GPU-waits measurement.

Raw task counters retired123.409/123.382 million instructions/ref OFF, versus
120.265/120.139 million ON: roughly2.5% fewer instructions WITHOUT a CPU-time win.
S1 used more total cycles and both ON runs more raw system ticks than the OFF
controls. These counters do not establish a scheduler, cache-miss or kernel cause.

The quiet OpenGL controls used16.897/16.744 ms processCPU/ref and16.606 ms mean
refresh time, versus accepted Metal controls18.649/18.681 CPU and16.874/16.742 mean.
The remaining CPU gap in this bracket is about1.75-1.94 ms/ref. Owner CPU, process
CPU, native wall and GPU spans overlap and must not be added. A near-paced mean
does not demonstrate equivalent CPU headroom or tails.

## What this ruled out and what remains

The existing candidate performs an eligibility map lookup and then repeats lookup
and lane checks on common fallback queries; only about three large queries/ref
benefit. That is a source-visible overhead to isolate, not proof that it caused
all measured regression. A future implementation should preserve a single region
traversal on the common path, including exact generic callback/error ordering,
rather than repeating this flag or sweeping a cache/queue size. It needs its own
reviewed correctness and timing gates. No corrected algorithm or further quiet
retry was run here. Publication/map updates and native resource/submission CPU
costs also remain; no claim that polling alone explains the gap.

Both captured upper screens show Gadd's lab. At the selected terminal point the
lower screen is flat; the retained Metal maroon versus OpenGL black clear-color
difference remains. There is no exact cross-renderer pixel or universal title
compatibility claim.

## Evidence and reproduction

Local root: `outputs/cara-m1-warm-boundaries-20261210/FINAL-GATE.json`. It binds the
first warm profile, detailed census, actual component, every-query oracle and ONE
quiet bracket plus analyses. Reviewed local scripts and hashes are retained under
`repro/`; they depend on the retained app manifests, original-data inventory,
authentic console config and replay helpers and are not portable standalone runs.

The query component can be reproduced from a completed native Mac build with:

```
python3 tests/run_metal_query_graph_test.py --build-dir /path/to/native-build
```

This links the fixture against that exact build; use the established app exclusion
and owned-job monitor when testing alongside installed Cara. It is not a gameplay
benchmark or automatic authorization to interrupt a running app.

Exact measured products were frozen at
`/Volumes/Fast/GPT/cara-m1-private-byte-output-20261209/frozen-m1-query-graph-17fd6d72`.
The first two diagnostic products are separately retained. Later test/docs/private
selector commits do not represent another measured binary. Query reuse and
fragment reuse remain explicitly OFF; packing and cache24 stay ON. No install,
public promotion, daemon signal or unrelated device action occurred.
