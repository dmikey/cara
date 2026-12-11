# M4 completed-writer memo: CPU reduction, tail guard failed

The existing default-off completed-writer cache reduced CPU use in one matched M4 Luigi bracket, but **failed the predefined tail guard**. Keep it off; do not repeat this closed bracket or promote it as a hitch fix. The diagnostic oracle and exact full results are retained in [the measured report](m4-writer-completion-20261211.json).

## What was tested

Source `531d03d5d2e38c2aaed00ca3c6bc5895c53c66f5`, signed private app `com.dmikey.cara.m4transfer`, version 1211.2. Same binary for all cases. Physical M4 iPad, FastInterp, fixed CLK 100%, all four timers, 1x, sound enabled, speed cap 100%, Adaptive Frame Skip and adaptive CPU off. Full original vertex/reference/quaternion and transfer work; no CPU vertex fallback. Normal boot through title and Gadd introduction, 3,000 refreshes, nineteen identical A presses. This is not mansion Gate traversal.

Retain packing, linked-contract-cache24, parallel MSL emission and linear-transfer bytes-only in the private Metal controls. LCD overlap stays off after its separate rejection. Fragment-translation and query-proof-graph experiments remain off. Fresh Cara caches per case; driver cache preserved/unknown. No driver-cold claim.

The cache records success only after the original command, predecessor and validation checks complete. Command/resource/dependency references remain alive and immutable. Completion does not prove current guest bytes: range, alias, authority and invalidation checks remain mandatory. The new instrumentation measures actual hits, not just an enabled flag.

An independent oracle reruns the byte-identical original Status body at every KnownComplete call site, including Covers and ValidateProducerCompletion. Thread-local suppression disables nested writer memos and stores during this comparison. Existing predecessor/receipt policies are unchanged. A mismatch declines the shortcut, increments a failure counter, and the correctness gate rejects any observed failure. Counters are thread-local: observed owner-thread closure is not an aggregate all-thread failure-injection proof.

The diagnostic pair passed: **11,765,881 observed hits, 11,765,881 original checks, zero mismatches**, 32,704 stores. Both selected LCD panels at 2399/3000, 25 guest-tick/PICA windows, nine whole-process GPU-work counters and all NAND/SDMC/sysdata bytes matched. OFF also matched the retained pre-instrumentation control. Original status body byte equality was checked independently. Build, signing, native completion and exact owned UIKit cleanup passed. Source-staging anchor failures were preserved and corrected before the sole build; no native retry occurred.

## Quiet results and decision

One GLES / OFF / ON / ON / OFF / GLES bracket ran once per case, with fine counters, oracle, late trace and queue timeline off. All six full case gates passed. CPU scopes overlap and must not be added. Values are milliseconds per refresh; warm CPU window is 2401-2760.

| Case | Warm owner CPU/ref | Warm process CPU/ref | Refresh2706 | Sum2704..2708 | Cold531 |
|---|---:|---:|---:|---:|---:|
|gles-a|12.310004|13.388956|22.186833|84.809417|79.586500|
|metal-o1|14.286969|17.002020|26.536917|84.773375|578.192042|
|metal-s1|14.208246|16.939178|27.446375|84.529917|564.020125|
|metal-s2|14.196739|16.923800|27.257667|84.536250|566.775625|
|metal-o2|14.253128|16.968895|27.298458|84.340042|567.987792|
|gles-b|12.493515|13.585081|21.279625|84.794375|76.950166|


Mean warm owner CPU fell 14.270048 -> 14.202492 ms/ref (0.067556 ms, about 0.47%). Both ON cases were below both OFF cases by 0.044882 ms, exceeding 0.033841 ms OFF drift. Whole-process CPU fell 14.791813 -> 14.751275 ms/ref (0.040537 ms, about 0.27%). These are modest CPU savings, not the instrumented 0.79 ms status-walk scope: the latter includes nested calls and many clock reads.

The 601-1200 worst frames were OFF 18.088459/18.386666 ms and ON 18.758375/18.255167 ms. The largest ON value exceeded the largest OFF value by 0.371709 ms, above 0.298207 ms OFF drift. That fails the predeclared no-tail-regression gate. A single bracket does not prove causal regression, but does not justify enabling it. The initial provisional CPU-only acceptance was corrected after the complete guard evaluation; the final decision is CLOSE_OFF.

Refresh 2706 remained 26.54/27.30 ms OFF versus 27.45/27.26 ms ON. The 2704-2708 sums and remaining guards are in the JSON. The half-second first-use pause at531 also remains. No CPU optimization here eliminated either hitch or beat GLES.

## Remaining measured costs and proof limits

The new OFF diagnostic at531 recorded 37 translations taking 497.077 ms, 19 vertex libraries taking 11.230 ms, 19 fragment libraries taking 1.737 ms, and 30 PSOs taking 8.601 ms, within a 563.966 ms refresh. Stage work can overlap; do not add these scopes. The dominant residual cost in this driver-warmed observation is Cara's translation, not native library compilation. Across the whole diagnostic run vertex parsing was 298.250 ms and vertex MSL emission 258.469 ms. Those totals do not isolate531.

At2706, 698 draws and12 PICA lists were recorded, versus349 draws/6 lists in adjacent2705 and2707; no shader translation, native library/PSO creation, upload-arena wait or submission-pressure wait was recorded in that refresh. The receipt wait in the preceding frame-numbered callback was1.022 ms; only0.0065 ms was owner CPU. That wait is not the entire26 ms refresh. Per-refresh GLES draw counts were not exported, so no claim that its workload shifts identically across these five refreshes.

Selected same-renderer pixels are exact. Center-resampled cross-renderer upper panels have small RGB differences (mean absolute channel difference0.125 at2399 and0.308 at3000); this resampling is not an exact-output oracle. Lower panels are blank cutscene colors at both selected points. Both upper captures visibly show Gadd's lab. Do not claim animated lower-screen, full Gate traversal or cross-renderer pixel-perfect proof. Audio engine was unmuted; no listening-quality proof.

The learned-cache result is separate: [553 ->39 ms at531 on the exact-cache repeat](m4-lcd-overlap-cache-20261211.md), with97.7 ms startup preload. It does not remove first-use translation on an unseen cache. Compiler size/noinline options already have retained experiments in [native Metal notes](native-metal-build.md#concurrent-cold-metal-compilation); do not repeat those as a new lead.

Private artifacts and exact repro tools: `/Volumes/Fast/GPT/cara-m1-private-byte-output-20261209/artifacts/m4-writer-completion-20261211`. No ROM, game shaders, caches, signing material or guest saves are committed. No public app/default, Android or phone change. The installed private1211.2 contains the diagnostic code, but no persistent completion-cache activation.

## CPU trace attempt failed; replay completed

A distinct observer run attempted a35-second Apple Time Profiler attachment to private PID61108 on the physical M4. Instruments listed the correct unlocked device, but returned exit21, `Cannot find process for provided pid: 61108`, despite devicectl reporting and monitoring that exact owned process. The attach command began about129 ms after the launch receipt was written; whether Instruments target publication/readiness caused this failure is not established.

The harness subsequently completed all3,000 refreshes, result0, shutdown marker, original settings and owned UI cleanup. This is **not** a captured CPU profile. `CPU-PROFILE-PLAN.json`, `CPU-PROFILE-RECEIPT.json`, the original trace error and replay exports remain private. No native retry, user app termination or unsupported CPU attribution followed. Translation subphase totals above remain instrumented spans, not CPU-counter/sample evidence.
