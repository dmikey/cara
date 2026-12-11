# M4 Metal CPU gap with fine timing disabled, 2026-12-11

The next comparison kept the installed private 1211.6 binary unchanged and disabled Metal fine clocks, early profiling, late owner spans and queue-wait timelines. Completed-refresh signposts, owner/process CPU rows and Instruments Time Profiler remained enabled. Both actual profiles passed exact guest tick/PICA window ledgers, selected LCD captures at 2399 and 3000, persistent files, target device/PID, nominal endpoint thermal state and owned UI cleanup. FastInterp at 100% guest CPU, all four timers, sound, 1× resolution, a 100% speed cap and frame skip off remained fixed. Metal kept parallel parsing enabled and the rejected exact texture SIMD option disabled.

The workload is the same 3,000-refresh normalboot title/introduction/Gadd conversation. It is not mansion Gate traversal. Both selected lower panels are blank; capture hashes prove within-backend selected-output preservation, not whole-VRAM, animated lower-screen, cross-renderer pixel identity or audio listening parity.

Across refreshes 2401–2760, owner/process CPU was 14.286756/17.159220 ms per refresh for Metal and 12.373313/13.475703 for GLES. These instrumented measurements identify the gap; accepted quiet performance needs its own matched controls.

In refreshes 601–1200, the nearest Metal caller for owner Running samples included ResolveBytes at 475 sample-weight ms, producer-predecessor status at 405, upload Copy2D at 370, draw encoding at 335 and texture validation at 265. In refreshes 2401–2760, ResolveBytes at 285 and predecessor status at 235 remained prominent. Apple AGX BlitUtil resource-overlap tracking had 180/120 self sample-weight ms in the two windows. These variable context-switch sample weights are statistical attribution, not CPU durations or independently recoverable milliseconds; inclusive paths overlap. Pacing nanosleep stacks are excluded even when Instruments labels them Running.

This points first to the raw byte resolver's per-span blit setup, rather than another byte-comparison primitive. It validates the full original ownership list, then may submit hundreds of small staging copies. We retain all writer/status/range/hazard/error checks and the complete staging payload.

## Avoiding a duplicate experiment

Commit `30309847` previously tested exact adjacent raw-copy unions on M1 and found zero eligible unions across 661,440 spans. That closed route is not repeated. A separate earlier two-buffer direct-retile route saved local CPU but failed whole-replay/presentation guards and stays off; it is not silently enabled here.

The accepted M1 restored-source bundle includes a different checked row-gather path: PlanTwoSourceCopyRows proves exact source/destination strides and nonoverlapping destination spans, then the existing word-copy compute kernel writes the same staging bytes. It keeps staging and all original per-writer checks. The current iPad Metal policy does not enable its two flags. Testing those flags separately on M4 is distinct from repeating adjacent coalescing or adopting the rejected direct-retile bundle.

The first actual M4 activation case replaced 7,179,424 eligible staging blit calls with 17,488 word-copy compute dispatches across 8,744 plans. Of these, 2,987 plans used the shared copy pipeline. Selected both LCD outputs, whole original measured GPU work and persistent bytes matched. This proves activation and selected correctness, not a measured whole-workload speedup. Quiet controls and all tail/CPU/opening guards decide adoption.

Full traces, target receipts and exact plans are retained under `/Volumes/Fast/GPT/cara-m1-private-byte-output-20261209/artifacts/m4-production-cpu-trace-20261211`; the separate gather experiment is under sibling `m4-resolved-row-gather-20261211`.

## Matched quiet outcome and tail diagnosis

All seven row-gather device gates passed. Warm owner CPU averaged 14.248416 ms/ref OFF and 13.500042 ON, saving 0.748375 ms/ref; process CPU averaged 16.980579 OFF and 16.193512 ON, saving 0.787067 ms/ref. Both ON runs separated from both controls by more than control drift. Early 601–1200 process CPU also improved beyond drift. The opening and adjacent opening window did not regress beyond the same-parser control drift.

The complete adoption gate nevertheless failed. Early p99 rose from 26.946292 to 28.047500 ms, warm p99 from 20.915855 to 21.153438 ms. One late five-refresh sum exceeded the very small control drift. The candidate remains off by default: a CPU saving is not a claim that all frame tails improved.

One new gather-enabled Instruments run kept fine clocks off and passed its screen/work/cleanup gates. Comparing retained per-refresh ledgers showed identical PICA lists, draws and top swaps at every one of the 3,000 refreshes. At 2706, owner CPU fell from 15.384 to 14.706 ms while pacing-stack weight grew from 9.283 to 9.900 ms; the elapsed interval stayed near 26.65 ms. At 2708, owner CPU fell from 14.501 to 13.761 ms and pacing weight grew from 6.130 to 7.254 ms. These are separate diagnostic runs, not additional quiet controls. They show that this sampled late tail is not explained by simply replacing the CPU saving with a longer visible GPU wait.

Refresh 482 remained expensive in the gather trace: 29.270 ms elapsed, 16.406 ms owner CPU and about 12.571 ms pacing-stack weight, compared with 27.383 / 15.274 / 11.847 ms in the baseline trace. The gather trace only covered completed-refresh markers 426–3000, so earlier tails at 21, 43, 92 and 132 have CPU rows but no attached sample evidence. No GPU tiling/saturation cause is inferred from CPU samples alone.

After eliminating most blit setup, native predecessor/status work became the leading remaining Metal caller in the sampled 601–1200 window. A separate isolated M4 check of the existing M1 native publication ledger completed its native workload but failed the required activation witness: that witness was logged only at authority destruction and was absent from the exported log. Its timing bracket was not released. The failed receipt remains retained; passive CSV counters are being added before a new observer build. No failure was silently converted into a pass or retried unchanged.
