# M4 refresh-aligned Metal and GLES CPU traces, 2026-12-11

## Scope

Private source `696ffba2`, build 1211.5, physical iPad Pro 11-inch (M4), iPadOS 27.2.1. Three first actual profiles: Metal parallel parse enabled, Metal serial parse, GLES. FastInterp, fixed guest CLK 100%, all four timers, native resolution, sound, 100% speed cap, Adaptive Frame Skip disabled. Full original vertex/reference/quaternion work and ownership/error checks remain enabled. Public GLES defaults are unchanged.

These are normal boots through title, intro and Gadd lab, 3000 refreshes, nineteen six-refresh A presses at 60..2760 step 150. They do not prove mansion Gate traversal. Captures at 2399 and 3000 verify both selected LCD outputs against retained controls within each backend; the lower LCD is blank in these samples. No cross-renderer pixel identity or listening test is claimed.

All three full gates passed: guest ticks and PICA window counts, Metal whole-work counters, selected LCD pixels, persistent bytes, nominal endpoint thermal state and explicit owned UIKit process cleanup. A locked preflight launched no native process; its receipt remains retained. No runtime retry was used.

## Refresh alignment and CPU evidence

The default-off frontend observer emits completed-refresh signposts and records owner/process CPU deltas. Signpost intervals reconcile with existing elapsed refresh intervals to within 0.006 ms. Instruments recorded kernel stacks, waiting threads and context switches. Context-switch sample weights are not physical CPU durations: some nanosleep stacks were labelled Running. Pacing stacks are reported separately. Clock/getrusage deltas provide the CPU measurements.

At refresh 2706:

| Backend | Elapsed interval ms | Owner CPU ms | Process CPU ms | Pacing stack weight ms |
| --- | ---: | ---: | ---: | ---: |
| Metal, parallel parse | 24.827 | 16.149 | 19.192 | 7.715 |
| Metal, serial parse | 25.865 | 16.489 | 19.712 | 8.323 |
| GLES | 22.303 | 13.144 | 14.167 | 8.275 |

Each backend executed 12 lists and 698 draw requests in that refresh. The refresh interval includes the preceding iteration's intentional pacing sleep because the existing boundary timestamp precedes the pacer. We retain that metric and do not remove pacing to manufacture a gain. Other tails are genuinely CPU-heavy: parallel Metal refresh 832 took 19.484 ms elapsed / 19.430 ms owner CPU; serial Metal refresh 1013 took 22.067 / 20.570 ms. There was no shader build at 1167 or 2706. Parser-worker cleanup has not been established as their cause.

Metal fine phase clocks add observer work that GLES does not have. Phase spans overlap and cannot be summed. These profiles identify callers; quiet controls are necessary to establish a production saving.

## Measured next target

In owner-thread comparison samples across refreshes 601..1200, texture-source validation accounted for 365 sample-weight ms of memcmp, immutable vertex texture checks 110, index scanning 5 and fragment configuration 5. Those weights are statistical attribution, not recoverable CPU milliseconds. Fine clock calls were also prominent and are diagnostic overhead.

FCRAM does not have the complete write-notice coverage used by canonical VRAM residency. Skipping texture byte validation based on an assumed epoch would weaken correctness. The isolated next experiment retains every byte/alias/lifetime check and tests an exact equality-only ARM64 SIMD implementation against original memcmp. It is default-off and has no demonstrated device performance result yet.

The first standalone fixture timed out because its alignment loop used `y != 32` with a step of three. The failed receipt, source and cleanup are preserved. Changing the bound to `y < 32` yielded 976,873 passing comparisons, including guard pages, alignments, bit flips, overlaps and mismatch positions. The helper algorithm itself was unchanged. CPU correctness is not an M4 gameplay or speed result.

## Artifacts

Local trace root: `/Volumes/Fast/GPT/cara-m1-private-byte-output-20261209/artifacts/m4-late-tail-trace-20261211`. Each trace has exact target/PID, recording settings, exported samples/signposts, per-refresh CPU/work rows, full-gate and owned-cleanup receipts. `copy-compare-callers.json` retains caller attribution. XML analysis failures and parser corrections are retained; correcting offline parsing did not rerun native workloads.

Candidate root: `/Volumes/Fast/GPT/cara-m1-private-byte-output-20261209/artifacts/m4-exact-texture-equality-20261211`. CPU source/binary gates, original timeout, fixture review and subsequent private build/signing receipts are retained. Actual M4 comparison and timing decisions must be recorded separately before adoption.

## Completed candidate decision

The CPU-verified exact-equality candidate was built and signed as private 1211.6 from source `87a0b955`. An actual M4 diagnostic case compared 2,553,770 requests / 24,222,536,704 bytes to original memcmp with zero disagreement. All selected pixels, guest work and persistent bytes matched.

Eight subsequent quiet cases completed: GLES, serial Metal, parser-enabled equality OFF, equality ON, ON, OFF, serial Metal, GLES. Every case passed correctness and cleanup gates. The candidate is **CLOSE_OFF**: warm process CPU averaged 16.990951 ms/ref OFF versus 17.017878 ON. Several early/warm CPU and tail guards also failed beyond the control drift. No performance benefit is claimed and no public default was changed.

Opening 531 remained lower with parallel parse plus the candidate (552.182 / 551.955 ms) than serial controls (589.895 / 569.803 ms), but the between-control margin 17.621 ms was smaller than serial drift 20.091 ms. The prior opening improvement is not reversed in these observations; this bracket does not independently pass its strict beyond-drift guard. The hitch is still substantial and is not fixed completely.

GLES warm owner/process CPU was 12.391–12.557 / 13.472–13.646 ms/ref. Parser-enabled Metal equality-OFF measured 14.249–14.285 / 16.973–17.009 ms/ref. These quiet figures confirm remaining owner and worker CPU costs; rewriting a byte primitive did not close them. Full per-window p50, p99, worst refresh, slowest rolling 120 and guard decisions are retained in [the exact equality report](m4-exact-texture-equality-20261211.md) and its adjacent JSON. No stopped/failed stage was silently retried.
