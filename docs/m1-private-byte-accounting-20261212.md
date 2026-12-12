# Private byte-output demand and wait accounting

December 12, 2026. The isolated engine build and actual same-binary OFF/ON correctness/demand pair passed. The performance route is **closed, default OFF**: warm process/owner CPU and kernel cost did not improve meaningfully in the diagnostic. No quiet timing cohort, activation or promotion follows.

The original full component's 1,595 GPU checks, 24 exact original-kernel pairs and 144 explicit CPU export ranges are reused from commit600efda3. They were not repeated. The source-equivalence gate removes only enumerated observation calls and the first actual-resource log marker and then matches all four tested algorithm files byte for byte. No original allocation, GPU operation, predicate, producer/predecessor check, wait, error return, publication or CPU copy is removed.

## What is measured

`CARA_METAL_PRIVATE_BYTE_OBSERVER=1`, together with the existing FRAME_COST diagnostic, exports process-cumulative metrics. Eligible outputs/bytes and actual Private allocations/bytes distinguish the requested option from resource use. All raw-buffer producer validation is observed, split into Shared and Private calls, including original Covers/size/producer/predecessor admission. Those intervals end before the exporter.

Private callback metrics separately record requested/aligned bytes, commit attempts, commits, successful completion versus failed original completion/error check, unclosed commands, wait begin/end, callback success/failure, and whole transaction plus readback-wait wall/actual calling-thread CPU nanoseconds. The observer receives results from the existing original Metal checks; it never queries command properties, adds a command or wait, retires a queue slot, changes authority or repairs a failure. Wait time is nested in transaction time, not additive with it or process CPU. Raw validation is separate from that callback scope.

Global atomics retain observations across translation units and callbacks. Clock failure/backward time, counter overflow, different caller thread, invalid sequence and unclosed commands are explicit invalid-data counters. Accepted diagnosis requires these zero; cumulative snapshots are not reset during gameplay. A process is the collection scope, not a game-global persistent cache.

When disabled, no observer clocks/counters or extra Metal property queries execute. Cached Enabled branches, scope bookkeeping and one identical first-eligible actual-resource log marker remain; this is not a zero-instruction-overhead claim. The physical marker reports false/true from the actual optional Private resource after allocation, rather than merely echoing an environment variable. It appears once per owner thread. Missing/filtered/ambiguous markers must fail a later activation gate.

Fine diagnostics must be separate from benefit timing, with observer off in both timing arms. New readback waits occur at the existing synchronous CPU visibility boundary outside ordinary queue-policy CSV. Zero queue CSV wait is therefore not evidence that waiting disappeared. Full process/owner CPU, kernel CPU, native lifetime, wall/frame tails and explicit new readback observations must be considered together.

## Proportional CPU proof

A standalone C++ unit compiled the shared frame-cost/observer headers without linking Metal or creating any GPU/guest context. It used actual monotonic and thread CPU clocks, with explicitly synthetic commit/wait-result signals solely to exercise the ledger. Eight disabled checks confirmed zero observer state/clocks/exported fields; nineteen enabled checks covered real-clock scopes, byte/count schema, successful and precommit-failed transitions, unclosed wait/command detection, foreign caller, overflow without wrapping and backward-clock rejection. ASan/UBSan were enabled. These 27 checks are not a GPU proof or a speed benchmark.

The initial standalone compile failed because its command omitted the explicit SDK context and could not find `<array>`; it exited1/reaped/unforced/empty before any CPU case. That failed plan, gate and receipt remain intact. A distinct source-reviewed correction added only the exact existing MacOSX27.2 SDK `-isysroot` used by the successful engine/component, without changing source, compiler, tests, bounds or sanitizers.

The corrected compile and disabled/enabled cases all passed, exited0/reaped unforced and left empty owned groups. Stage wall times were1.732s/0.568s/0.575s. Gate SHA-256: `bb1823541cb8fc5bd14a9629d3f39d7686f62638b4837695cece46a9826fcb08`. No full GPU fixture was rerun.

## Actual isolated build and device workload

Normal CMake-generated fingerprints and clean source `cfbacd42` produced isolated JIT Metal and OpenGL executables. Configure/Metal/OpenGL/audit passed in 51.390/457.082/14.258/1.158 seconds, with every owned child exited0, reaped, unforced and empty. Existing engines, apps and user data were preserved. Production SDL linkage was unchanged.

One actual normal boot per side used the same new Metal executable, Private output OFF then ON, with the observer ON in both. Policy-reference optimization stayed OFF; verified packing/cache/pacing and exact byte-only path stayed fixed. JIT, CLK100%, all four timers, sound,1x, cap100 and frame skip OFF matched. This is the smoky title, opening and Gadd lab workload, **not the mansion Gate traversal**. No host-idle admission, reversed/repeated controls or driver-cache isolation was performed; these are correctness and demand diagnostics, not adoption timings.

Both cases passed all3,001 retained state/work/tick/upload rows, four selected both-LCD checkpoints, persistent files and actual false/true resource markers. Native children exited0/reaped/unforced/empty. The retained Metal maroon versus OpenGL black lower-screen clear remains a known cross-renderer difference; this proves selected within-Metal equality only. Fixed clean-completion snapshot coverage excludes arbitrary failure/reset/savestate/other-thread behavior. Final LCD waiting and shutdown are outside the private transaction ledger but included in process/lifetime guards.

## Results and closure

Times are milliseconds; CPU entries are per refresh. The warm window is refreshes2401–2800. Whole replay is3000 refreshes; late is2801–3000. Ordered cold results are confounded and cannot establish a gain or regression.

| Measurement | Shared OFF | Private ON |
|---|---:|---:|
| Warm process CPU |19.170|19.215|
| Warm emulation-owner CPU |14.908|14.977|
| Warm user CPU |15.108|15.165|
| Warm kernel CPU |4.062|4.050|
| Warm mean / p50 |17.086 /17.147|17.137 /17.191|
| Warm p99 |18.464|18.702|
| Warm worst / refresh |19.250 /2586|20.113 /2790|
| Warm slowest120 |17.213|17.319|
| Whole process CPU |21.241|17.687|
| Whole p50 /p99 |17.727 /48.822|16.694 /27.614|
| Whole worst /refresh |19652.121 /516|999.843 /516|
| Late process CPU |22.132|22.311|
| Late owner CPU |17.375|17.808|
| Late p50 /p99 |17.436 /23.047|17.675 /23.712|
| Late worst /refresh |3824.191 /2857|255.362 /2857|

Warm retired instructions were137.662M/137.481M per refresh, with performance-core instruction fractions99.875%/99.859%. Those small changes do not establish speed. Process lifetime CPU was64.594/53.723s and native wall115.028/54.810s; the cold/order confound applies. Maximum sampled/receipt RSS was929,644,544/1,292,222,464 bytes, an observation rather than a controlled memory-regression result.

Both runs produced17,391 eligible outputs, representing3,395,465,216 cumulative logical bytes. ON physically allocated17,391 Private outputs; OFF allocated fresh Shared outputs. Both retained39,016 draw-group submissions,1,536,614 published draws and28,985 `copy_allocate` phase calls. The latter is not a total Metal-resource allocation counter. Storage mode changed; these counts did not. Private and Shared resources can both require AGX GPU mapping.

No CPU validation/export/readback callback or private transaction occurred in this complete fixed workload; all observer errors, caller mismatches and overflows were zero. This rules out a new readback-wait migration **here**, not in other games or arbitrary lifecycle paths. Whole request-site elapsed queue waits were8783.059ms/5904 calls versus87.765ms/115 calls. These exclusive request-site spans overlap other phase/oldest/reservation metrics and cannot be added to them. The large whole-run difference is cold-confounded. Complete queue-policy windows covered2520/2880 refreshes overall and240/360 in the warm window; warm queue and arena waits were zero in those covered windows only. Missing boundaries are not extrapolated.

**Decision: close this route default OFF, with no quiet cohort, unchanged retry or promotion.** The structural correctness proof is retained, but the warm process/owner/kernel results and unchanged allocation/submission counts do not support spending another matched runtime cohort on this variant. The prior kernel wiring sample was a useful lead, not proof that changing the storage mode would remove it. The next investigation must target a distinct, trace-backed owner/resource/encoding cost.

The local raw diagnostic and closure records remain retained. The published scalar-only summary gives measured values and their hashes without environment dumps, host inventories, local paths or guest data. Frozen source/failed-component provenance and the reused1,595-check GPU proof remain intact.
