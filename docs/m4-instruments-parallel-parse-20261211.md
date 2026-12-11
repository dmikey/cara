# M4 Instruments attached; parser overlap cuts opening hitch but fails later guards

Instruments now records the physical M4. One independent-stage parser experiment reduced the opening refresh from **574.746 to 552.517 ms** on average (22.230 ms, 3.87%), beyond OFF drift. Both SPIR-V stages and selected screen pixels matched the original. **The complete performance gate still failed** on later CPU/tail controls, so the option remains default OFF and is not promoted. [All measured cases and gates](m4-instruments-parallel-parse-20261211.json).

## Instruments attachment and actual CPU evidence

The installed Xcode 27.2 returned `Cannot find process for provided pid` when using the device UDID. Apple documents this exact issue 191118993 as resolved in [Xcode 27.3 release notes](https://developer.apple.com/documentation/xcode-release-notes/xcode-27_3-release-notes.md). No toolchain upgrade was needed for this investigation: `xcrun xctrace record --template 'Time Profiler' --device iPad --attach <ownedPID> --time-limit 35s` succeeded with the unique device name. Trace metadata independently identifies the physical iPad Pro 11-inch (M4), exact owned PID 61178, app path, and retained signed binary UUID AD04396C-5D27-32AC-B696-1CE77CDAFD45. Both recording and replay completed; the harness explicitly terminated only its owned UIKit process afterward. Instruments process exit metadata is not proof of a natural app exit.

The 35-second trace contains 31,276 running-thread samples at 1 ms sampling weight. Of 941 shader-related weights,497 were in GLSLang stacks,422 in SPIRV-Cross and22 in other translation work. These are statistical sample weights, not measured CPU durations or a decomposition of the497 ms refresh span. Inclusive call-tree values overlap. All observed shader weights were on P cores (CPU 6/7/8); this trace does not support blaming E-core scheduling for the shader work. The largest shader burst spans trace-relative 5.291-5.841 seconds, 530 sample weights; it was not independently aligned to an exact refresh timestamp.

The stacks include parser semantic-stack copies, symbol lookup and tokenization, plus MSL function emission, control-flow analysis and expression construction. `yyparse` had 321 inclusive sample weights, `CompilerMSL::compile` 398, and `CompilerGLSL::to_expression` 33. Some symbols remain deduplicated/unresolved (74 self samples); no precise attribution is invented for them. Kernel and waiting-thread stacks were not recorded.

A preparation inventory briefly listed the iPad offline and failed its assertion. A shell newline incorrectly allowed the profile script to continue. The script independently verified unlocked CoreDevice/ownedPID, and the successful trace independently proves the correct physical target and binary. This is retained as an orchestration failure, not a passed preparation gate. Proper-host quiet checks were run before sample analysis, not retrospectively claimed before this capture. All subsequent builds/install/case gates were checked sequentially. The trace is diagnostic, never used as a quiet timing control.

Private trace artifacts, rawXML, export hashes and original failure: `/Volumes/Fast/GPT/cara-m1-private-byte-output-20261209/artifacts/m4-translation-profile-20261211`. No raw trace or game shader source is committed.

## Rejected explicit-temporary experiment

The first distinct candidate enabled upstream SPIRV-Cross `force_temporary` only for vertex MSL. All original parse/link/interface/clip/GPU reference and actual work remained. All three manual-MSL/warmup/learning cache namespaces bound the immutable option before load. Source `b47bded1`, private 1211.3, one OFF/ON pair. Selected bothLCD pixels, ticks/PICA work, full measured GPU work and persistent files matched; actual option application was observed.

It did not reduce translation: refresh 531 measured 501.301 ms OFF versus 534.209 ms ON. Whole-run vertex MSL generation rose 260.677 to 386.852 ms. First ON vertex native library creation took 8.033 s and PSOs 4.098 s, with a 12.720 s refresh; OFF used previously exposed driver shader sources. That native first-exposure comparison is confounded and cannot all be blamed on the option. The measured translation and MSL costs provide no reason to proceed to another quiet bracket. This candidate is closed OFF, with no native retry or temporary-setting sweep.

## Independent-stage parser experiment and correctness

Source `f1ff277e9bef6f3625f96303e2736250906d0438`, signed private bundle `com.dmikey.cara.m4transfer` version 1211.4. `CARA_METAL_PARALLEL_PARSE=1` lets an independent fragment TShader parse while the owner parses the vertex TShader. Each owns its own pool; parsing sets a non-owning thread-local allocator pointer. The future is declared after both shader objects and joins before either pool is destroyed, including owner exceptions. Full pair linking,mapIO,SPIR-V emission,interface/resource checks and binding assignment still occur only after both parsers finish. Thread-start failure preserves the original serial path; parser errors propagate. No TShader is reused in two TPrograms and no AST is shared during parsing.

`CARA_METAL_VERIFY_PARALLEL_PARSE=1` creates fresh serial shader objects and a fresh program for each full-pair oracle. Both emitted SPIR-V arrays must match byte for byte. A scope restores the original still-live program allocator after oracle objects are destroyed. Diagnostics observed **27 actual parallel requests,27 equal vertex+fragment outputs,zero mismatches**. The oracle duplicates CPU compilation and is excluded from quiet timing.

The normal-boot 3,000-refresh OFF/ON pair passed selected top/bottom panel hashes at 2399 and 3000,all persistent NAND/SDMC/sysdata bytes, 25 guest-tick/PICA windows and nine whole-GPU-work counters. The serial control also matched the retained original control. FastInterp, fixed CLK 100%,all 4 timers,1x,sound on,100% speed cap,Adaptive Frame Skip/adaptive CPU off,full original vertex/reference/quaternion work and no CPU vertex fallback were retained. These settings do not make it JIT or prove uncapped headroom.

Vertex temporaries,completed-writer memo,LCD overlap,fragment-translation reuse and query-proof-graph experiments remain off. Retain the previously tested private parallel MSL emission,packing,linked-contract-cache24 and linear-transfer bytes-only policies. The new immutable parser policy is bound into all three cache namespaces before load; existing content/build/device/OS guards remain.

## Quiet matched comparison

One GLES/OFF/ON/ON/OFF/GLES bracket ran once per case, successors only after full gates passed. Fine clocks,parser oracle,late trace and queue timeline were off. Every case completed normally with result0 and the shutdown marker; exact owned UIKit cleanup,nominal endpoint thermal state,selected bothLCD hashes and guest work/files passed. No natural UIKit process-exit claim. Fresh Cara caches; driver private caches preserved/unknown,so this is not a proven driver-cold experiment. CPU scopes overlap and must not be added.

|Case|531 ms|529-540 sum ms|Warm owner CPU/ref|Warm process CPU/ref|2706 ms|
|---|---:|---:|---:|---:|---:|
|gles-a|81.635500|281.275084|12.621979|13.696025|21.337583|
|metal-o1|580.185791|871.560042|14.225464|16.951528|27.488084|
|metal-s1|551.243000|838.689167|14.276192|16.979800|26.675750|
|metal-s2|553.790750|841.204333|14.212832|16.911942|26.339250|
|metal-o2|569.307042|856.961959|14.269080|16.961033|26.961042|
|gles-b|80.384334|281.795500|12.442889|13.536147|21.924708|

Both ON531 values were below both OFF by 15.516 ms,larger than 10.879 ms OFF drift. The529-540 aggregate also passed: 15.758 ms between-control margin versus 14.598 ms OFF drift. Thus the opening improvement did not simply move to the next few refreshes. It remains a small fraction of the remaining roughly 0.5 s opening stall; GLES531 was 80.384-81.636 ms in this bracket.

The full no-regression decision failed. First 600 p99 was 26.846/28.369 ms ON versus 27.089/27.192 ms OFF. In 601-1200 the second ON worst was 20.7115 ms versus 18.3768/18.1713 OFF. Process-CPU guards in 601-1200 and 2401-2760,plus the 2704-2708 sum,also exceeded their OFF-drift allowances in at least one ON result. See every value and threshold in theJSON. Refresh2706 itself did not improve consistently. Diagnostic 1167 and 2706 recorded no shader translation/library/PSO work; the fine observer and quiet run are separate,so this is not exact same-run causal attribution.

Whole-process CPU averaged 14.821480 to 14.814504 ms/ref,a 0.006976 ms reduction whose between-control margin did not exceed drift. Do not call this a demonstrated whole-workload CPU reduction or a Metal-over-GLES win. The later-tail observations do not prove the parser caused every outlier, but the experiment does not pass the predefined overall gate. **CLOSE_OFF; no default promotion or repeat of this closed bracket.**

## Screen and coverage limits

Panel pixels are byte-exact within each renderer's matched controls. These two selected lower-screen cutscene images are solid blank colors; they do not verify animated lower-screen gameplay. Both upper panels visibly show Gadd's lab. Previously retained center-resampled cross-renderer upper captures have small RGB differences and are not an exact-output oracle. This run covers title/intro/Gadd normalboot,not mansion Gate traversal,whole VRAM,everyCPU register,all games or listening-quality audio proof. No guest work,checks or effects were skipped to claim speed.

The existing learned-cache repeat result remains separate: [553 to39 ms at531](m4-lcd-overlap-cache-20261211.md),with 97.7 ms startup preload. That is not a first-ever shader translation fix. Remaining work needs actual reductions in repeated compiler front-end/MSL work and clean late-frame controls; thread overlap alone does not establish lower total CPU cost.

All exact build/sign/replay/analysis tools and receipts are private under `/Volumes/Fast/GPT/cara-m1-private-byte-output-20261209/artifacts/m4-parallel-parse-20261211`. The explicit-temporary failure is retained alongside it. No cartridges,captured source,caches,signing material or user saves are committed. Public apps/defaults,Android and phones are unchanged. Private 1211.4 is installed,but neither rejected experiment is persistently enabled.
