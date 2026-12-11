# M4 LCD overlap rejected; learned-cache replay verified,2026-12-11

The LCD overlap candidate passed correctness but **failed the quiet performance gate**. It stays defaultOFF. The existing learned shader cache separately removed the repeat-run translation hitch at531:553.029→39.393ms,with97.728ms startup preload. This is not a cold first-use fix or a Metal-over-GLES result. [Full results](m4-lcd-overlap-cache-20261211.json).

## Exact candidate and controls

Source`0fa34a557c6f2dd68cc62c388ee5d9209546fc3b`,private bundle`com.dmikey.cara.m4transfer` version1211.1. Same binary nativeMetal/GLES3; FastInterp,CLK100,all4timers,1x,audio engine on,100%cap,frame skip/adaptive CPU off,full original GPU vertex/reference/quaternion work,no CPU vertex fallback. Normalboot3,000refreshes,nineteen A presses60..2760 step150,each6refreshes: title/intro/Gadd lab,not full mansion Gate traversal. Fixed authentic config andRTC. Retain private parallelMSL1,bytes-only1,packing1,cache24,originalM4 queue/upload policy; rejected fragment/query caches OFF.

`CARA_METAL_OVERLAP_LCD_VALIDATION=1` snapshots the identical original mandatory receipt set before preparation. It encodes LCD commands while earlier checked sampling work runs,then validates before both commit sites,presentDrawable or image-history publication. Capture,coalesced/nil-drawable commits are gated; early returns and preparation exceptions retain original checks; throwing validation is not repeated. Uncommitted command buffers retain source resources. No checks,draws,transfers,guest timing or errors were suppressed. DefaultOFF. Public apps/settings unchanged.

One diagnostic OFF/ON pair showed actual order change and exact bothLCD panels2399/3000,25 guest-tick/PICA windows,full original measured GPU work andallNAND/SDMC/sysdata bytes. In the late trace OFF validated0.903ms,then preparedLCD0.411ms; ON preparedwhileGPUworked,with0.154ms validation remaining inside0.594ms LCD scope. These are overlapping diagnostic spans,not a whole-frame win.

One fine-counter/oracle/trace-OFF bracket G1/O1/S1/S2/O2/G2 ranonce each; all six full gates passed. Fresh private local caches,driver caches preserved/unknown. Milliseconds; CPU columns are warm2401–2760 and overlap.

|Case|2706 elapsed|2704..2708 sum|Owner CPU/ref|Process CPU/ref|
|---|---:|---:|---:|---:|
|gles-a|21.660|85.132|12.141|13.204|
|metal-o1|25.411|84.838|14.167|16.859|
|metal-s1|26.965|84.872|14.243|16.949|
|metal-s2|27.140|84.568|14.231|16.940|
|metal-o2|26.844|84.647|14.279|16.972|
|gles-b|22.483|84.685|12.318|13.403|

Both ON2706 results exceeded both OFF results. The five-refresh aggregate did not pass beyond-OFF-drift improvement. Local receipt overlap therefore **does not justify activation**; do not repeat this completed bracket or claim it solved the dip. The candidate remains retained/defaultOFF for investigation. It was not validated with adaptive presentation enabled or all drawable-failure paths ondevice.

## Existing cache: first learned session vs exact-cache repeat

A separate first learning-enabled normalboot created137 exactMSL pairs in30,138,599bytes,plus recipes/binary archive. `CARA_METAL_PIPELINE_LEARNING=1`,MSL learning1,full-prewarm0,LCD overlap0 in both cases. The secondcase copied only this exact cache into fresh config/game data; no save state or foreign guest state. The cache digest and cloned basis are retained. Both selected LCDs,all persistent guest bytes andguest/PICA/full measured work matched.

First run531:553.029ms,37 translations,19 vertex libraries,19 fragment libraries,30PSOs. Repeat531:39.393ms,**zero draw-time translation/library/PSO calls**;538 fell95.835→17.236ms. Startup loaded258 prepared recipes with153 archive hits and0misses in97.728ms before the benchmark timer. First learning run still has the cold cost; these results do not prove first-user/first-area compilation fixed. The existing cache is enabled for ordinary Metal play; previous isolated cold comparisons intentionally disabled it. Bundle version/core fingerprint are in the current cache key,so app updates can invalidate it; no key was weakened here.

The repeat's full worst was93.365ms at2400,charged by the explicit2399 capture. The report includes allframes and separately names that single observer exclusion; it never silently removes tails. The2706 dip remained27.296ms. Learned reuse is a shader-stall result,not proof the lateGPU/CPU gap is closed.

## Observer correction,without native retry

The repeat core completed3,000refreshes,result0,normal settings,post-shutdown marker andowned UI cleanup. Its original harness result failed because it expected INFO-level late trace lines. `FileBackend::Write` flushes the file on Error entries only; an idle UIKit process can retain INFO tail in stdio buffers. The original failure remains in`learn-reuse-attempt-1/RESULT.json`; retained-only`REANALYSIS.json` checks allruntime invariants,cachebasis,pixels/files/work,andzero runtimecompile calls. No game/native retry occurred.

Startup preload runs on another thread; its native/MSL phase counters are thread-local and not merged into the emulation-thread profile. Thus owner`runtime_msl_disk_hits=0` cannot disprove startup cache use. Full startup CPU/translation was not measured,so no zero-startup-work claim. The97.728ms startup log and retainedcache provide evidence without pretending these owner counters cover it.

Raw private artifacts and scripts:`/Volumes/Fast/GPT/cara-m1-private-byte-output-20261209/artifacts/m4-lcd-overlap-20261211`. No cartridge,capturedgame source,cache or signing material is committed. Remaining work: reduce cold vertex parsing/MSL generation and identify CPU/GPU costs beyond the mandatory receipt wait; source-invalidation and repeated completed-writer checks are leads requiring distinct evidence,not accepted changes.
