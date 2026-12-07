# M1 checked draw-to-display composite: correct, no accepted steady-state win

Tested engine `f7ec85adee60f34338ffce33204a86a65a2c55c2`, Metal SHA `23b40f9047e054cc6de9ad3391fadec811ed8c7746908c20d392ac5064946516`. Private feature remains OFF; installed apps, public main and defaults unchanged.

Exactly one quiet G1 OpenGL / O1 Metal OFF / J1 ON / J2 ON / O2 OFF / G2 OpenGL bracket followed the two-case admission gate. All six native processes exited0, were reaped without forced cleanup, and left empty owned sessions. Installed-app data remained unchanged. JIT, 100% guest CPU/all four timers, 1x, SDL sound, pacing on, frame skip off, complete original vertex/reference/quaternion work. No omitted work or diagnostics replacing rendering. Fresh local Cara caches; private driver warmth unknown.

## Main window: refreshes 2400–2800

| Case | Process CPU ms/ref | Owner CPU ms/ref | Wall mean ms | p99 ms | Worst ms (refresh) | Slowest120 mean ms |
| --- | ---: | ---: | ---: | ---: | --- | ---: |
| G1 | 16.45219 | 9.21700 | 16.60741 | 17.61062 | 17.90725 (2751) | 16.67730 |
| O1 | 17.78418 | 13.51948 | 16.66465 | 17.10483 | 18.38558 (2706) | 16.68286 |
| J1 | 17.67897 | 13.50884 | 16.66777 | 17.15725 | 18.91992 (2441) | 16.68367 |
| J2 | 17.68122 | 13.52231 | 16.69224 | 18.47587 | 21.49375 (2761) | 16.76892 |
| O2 | 18.00635 | 13.69737 | 16.66421 | 17.23575 | 23.64433 (2511) | 16.71151 |
| G2 | 17.23961 | 9.50215 | 16.91089 | 26.08104 | 62.82079 (2668) | 17.87874 |

Both ON CPU values are below both OFF values, but closest margin0.10296ms is smaller than OFF drift0.22217ms. The mean OFF→ON difference is approximately0.215ms/ref (1.2%), which this bracket does not establish as a steady-state improvement. Do not claim the older2.2ms gap recovered or compare across older observer/binary runs for gain. OpenGL controls also drifted substantially: process CPU16.45219→17.23961ms/ref, p9917.61063→26.08104ms. No repeat to chase a better result.

Lifetime CPU and native wall have beyond-OFF-drift support, but main p99/rolling120, late p99 and whole mean guards fail. Performance gate is FALSE. These are observed bracket regressions, not proof the candidate caused each isolated host stall. Keep OFF; no promotion/retry/variant sweep.

## Safety and incidence

J1/J2 actually combined5686/5685 draw-to-display submissions. Every legacy draw publication validation remains: no validation deduplication, suppressed errors or unknown provenance acceptance. Unsupported shapes, full-depth aliases and incomplete native proofs keep the old path before sealing. Exact selected CPU/ticks/PC/work ledgers and persistent bytes match; Metal OFF/ON and retained-reference compositor+both LCD samples at800/1600/2400/3000 are byte-exact. All six main windows execute278153 draw requests,4782 command lists,4782 display transfers,3985 texture copies,6376 fills, software vertex draws0 and skipped draws0.

Cross-backend pixels are not exact. ON versus G1 top RGB MAE at800/1600/2400/3000 is0.09774/0.11735/0.12200/0.30311 on0..255, max channel error1/3/65/58. Bottom differs at800 only (MAE0.00015625, max4); later bottom samples exact. These existed in the unchanged Metal reference; this candidate introduced no new selected-sample differences. This is title/intro/Gadd lab replay, not full mansion Gate traversal or every-frame/whole-VRAM proof.

## Preserved harness failure and recovery

The first two-case harness failed only at its postexit Python reader import under -I/runpy, AFTER both native success and correctness markers. Original failed REPORT/RESULT remain untouched. Separate reviewed retained-only recovery binds exact reader/raw CSV/native/failed result hashes and passes; no native rerun. Quiet runner explicitly includes its own directory for imports. Analyzer source peer caught and fixed a prospective support-tuple KeyError before six cases launched; original pre-review files retained.

## Where to investigate next

The composite reduces physical submissions and conversion staging, but it does not remove fresh Shared byte-output allocations or all ownership machinery. The independent fresh-private-byte-output source audit identifies GPU consumers that can already accept Private tracked buffers; the existing CPU exporter assumes buffer.contents. A distinct future candidate needs a closed typed Private-byte writer with exact demand-readback, predecessor/error validation, partial-span correctness and retained backing lifetime. A global allocator flip, old pools or omitted CPU exports would be incorrect. This is source-only, not a measured allocation/IOMMU fix.

Lifetime kernel CPU remains high: Metal ON11.433/11.601s versus OpenGL6.379/6.413s, while Metal lifetime user CPU is lower. These whole-process figures include startup and cannot attribute the main-window gap to a resource, VM mapping or driver operation. Resource-creation/synchronization attribution is required before implementing that next candidate.

Full per-window and per-case metrics: `PERFORMANCE-ANALYSIS.json`; correctness and pixel deltas: `REPORT.json`. No new active jobs.

Local evidence directory: /Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-parallel-resume-20261207/m1/draw-display-composite-comparison-attempt-1

This documentation commit follows the tested engine revision; no further engine builds or runs.
