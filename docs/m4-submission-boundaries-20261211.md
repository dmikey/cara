# M4 command-buffer submission investigation, December 11, 2026

The restored renderer bundle reduced warm process CPU by **1.482014 ms per refresh**, but failed the frame-tail guards. It remains **off by default**. Public GLES and the private build's retained opening configuration are unchanged. No claim that Metal beats GLES follows from these results.

## Matched physical-device results

FastInterp, fixed 100% guest CPU, all four timers, sound, 1x resolution, 100% speed cap and Adaptive Frame Skip off were retained. Each case ran once on the M4; all functional gates passed. The workload was a 3000-refresh normal boot through the smoky title, introduction and Gadd lab conversation, **not mansion Gate traversal**. Selected captures of both LCDs and guest files matched within each renderer, with exact guest ticks and PICA work. The lower captured panels were blank cutscene panels; this is not animated lower-screen, whole-VRAM, cross-renderer pixel or audio-listening proof.

| Experiment | Warm process CPU saving | Complete result |
| --- | ---: | --- |
| Private color-import fusion | 0.469971 ms/ref | Early CPU benefit did not exceed OFF drift; tails failed |
| Whole-worker interactive QoS | 0.067632 ms/ref on Metal | Warm benefit did not exceed drift; opening and other tails failed; GLES CPU regressed |
| Exact accepted M1 renderer bundle on M4 | 1.482014 ms/ref | CPU and opening guards passed; p99 and late-tail guards failed |

Savings overlap and must not be added. The bundle's warm process CPU averaged 16.959107 OFF versus 15.477093 ON ms/ref; bracketed GLES averaged 13.495993. Owner CPU averaged 14.252668 OFF versus 13.009175 ON, with GLES 12.412434. Process CPU includes other threads and overlaps owner CPU.

At refresh 2706, bundle OFF measured 27.175125/27.269042 ms and ON 28.224208/27.026417 ms. The five-refresh 2704–2708 sum was 84.568792/84.618958 OFF versus 86.370709/84.592584 ON. Refresh 531 was 556.210625/551.884750 OFF versus 552.853417/549.509709 ON: the retained opening gain survived, but tails did not. Complete p50, p99, maxima, refresh indices, rolling windows and independent drift guards remain in the linked JSON reports.

## Where submissions occur

The retained diagnostic timeline had 133096 tracked commands: 133089 retained and seven missing retained identities, with zero dropped events. Warm 2401–2760 contained 5720 Draw, 4290 Display, 3575 Sample, 3575 Copy and 360 Present commands; no Fill commands. Display is category 4, not Fill. Texture-copy batching queued and committed 17271 copies with zero command buffers saved, so a larger batch limit has no demonstrated eligibility here.

Fusion actually adopted 14597 private color initializations into their first draw. The complete bundle diagnostic tracked 118502 commands (118500 retained plus two missing identities), about 11% fewer than the retained non-fused diagnostic. These are diagnostic runs with matched whole GPU work, not a precise per-command causal correspondence. Original initialization, draws, ownership, visibility, bounds, depth and error work remained intact. Genuine visibility boundaries still submit standalone imports.

CPU-only stack sampling separately found more IOGPU submission-path sample weight in Metal than GLES (484 versus 299 in the common warm window). These are statistical weights, not CPU durations or GPU utilization.

## Next diagnostic, not implemented

Separate pacing sleep and wake-up delay from GPU blocking before selecting another submission policy. Add opt-in measurements of requested pacing duration, actual pacing block wall time and owner CPU time after each refresh, without changing the deadline, sleep, guest ticks or GPU work. A refresh's elapsed interval includes the preceding pacing block; attribution must account for that boundary. Existing context-switch stack weights cannot quantify oversleep precisely.

Whole-worker interactive QoS improved the late dip but lost opening and CPU guards, so it is not a default fix. Scoped pacing-only QoS is merely an untested hypothesis requiring its own restoration proof and reviewed plan. No new pacing code, build or runtime variant was introduced in this pass. Private driver cache warmth remains unknown; fresh Cara caches do not establish a cold driver.

## Full reports

- [Private color-import fusion](m4-private-color-import-fusion-20261211.md)
- [Matched worker QoS](m4-matched-worker-qos-20261211.md)
- [Restored renderer bundle](m4-restored-renderer-bundle-20261211.md)
- [Frozen harness sources](experiments/m4-cpu-gap-20261211/README.md)
