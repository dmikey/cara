The owned-zero-tail comparison passed correctness, but did not produce a reliable CPU saving on the RG Slide. It remains private and disabled by default.

The implementation leaves guest reads, complete vertex materialization, index comparisons, resource checks, draw order and GPU work intact. It skips only a suffix whose zero contents are certified by both owned CPU shadows. The diagnostic verified 200,293 shortened comparisons against the original full-byte comparison, avoiding 271,532,888 requested comparison bytes. This is a logical byte count, not measured memory-bus traffic.

The same-build correctness pair matched both LCDs and guest ticks at refreshes 121, 241, 361, 481, 601 and 721. All required guest draw, transfer, staging, index, LUT and UBO-write counters matched; 280,436 guest draws were retained. The scene is the moving Gadd-lab ghost introduction followed by the Dark Moon cutscene, with a purple lower LCD. It is not the settled Gadd conversation.

The quiet comparison used JIT, fixed guest CLK 100%, GLES at 1×, frame skip off, UBO/state/layout/packed reuse on, sound unchanged, and identical original f380 Cara cache copies. Only the comparison flag differed. The verifier, new trace, GLES debug logging and phase-clock diagnostic were off in both arms. Existing 120-refresh CPU and rendering measurements remained enabled.

The primary metric was the sum of exclusive emulation-thread CPU categories over the three predeclared compile-free blocks ending 241, 361 and 601: 360 refreshes. It is not whole-process CPU. All four runs kept zero observed shader compilations in those blocks. No window or repeat was replaced.

| Run | Comparison | Emulation-thread CPU / refresh | Graphics CPU / refresh | Draw-submit elapsed / refresh | Largest block p99 | Worst refresh |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| O1 | Off | 29.347 ms | 20.614 ms | 5.368 ms | 42.26 ms | 48.61 ms |
| N1 | On | 29.231 ms | 20.291 ms | 5.290 ms | 38.05 ms | 48.11 ms |
| N2 | On | 30.726 ms | 21.446 ms | 5.574 ms | 40.69 ms | 50.36 ms |
| O2 | Off | 29.790 ms | 20.997 ms | 5.408 ms | 43.72 ms | 48.46 ms |

The control mean was 29.568 ms, compared with 29.978 ms with the candidate. The conservative margin, min(Off) − max(On), was −1.379 ms; the larger repeat spread was 1.495 ms. The candidate fails the predeclared acceptance rule. Guest execution CPU also drifted upward, so these measurements do not establish that the comparison itself caused the entire difference.

The full 122–721 interval also failed to show a CPU saving: 28.936 ms versus 29.326 ms. All excluded compile phases, per-block tails, submit costs, explicit GPU waits, UBO waits and sampled driver CPU/wall spans were retained. The frozen main summary omitted individual excluded-phase guards; a separate stricter report applies the already-requested rule without rewriting the frozen result. Those guards fail too. Neither report accepts the candidate.

Preparation elapsed averaged 2.020 ms off and 2.062 ms on. Draw-submit elapsed remained about 5.4 ms per refresh. Explicit measured GPU waits were about 0.005 ms; that does not mean the driver has no implicit waits. Sampled submit calls spent 95.3–96.3% of their sampled wall time on CPU. This does not distinguish useful driver work from busy polling, and the 1-in-64 samples are not extrapolated into whole-driver CPU time.

All four quiet runs matched the two selected canonical LCD captures and ticks at 121 and 721, all six guest-work vectors, and final guest files against the qualified control. With GLES debugging disabled, absence of debug messages is not proof of global GL-error absence; explicit capture error checks and the earlier debug-enabled correctness pair remain separate evidence. Direct capture CPU at 121 completes before the next CPU-window reset; later GPU, cache, retirement and pacing effects can still carry into measured windows.

The initial seed attempt, first CPU-build recipe failure, and first quiet-control orchestration failure are preserved. The latter required an optional phase-clock marker despite the quiet profile disabling it, and stopped at refresh 121 before the scored work; no candidate run or timing result from that attempt was used. The corrected quartet used a reviewed narrow guard repair with unchanged settings, cache, metric and acceptance rule.

All owned host groups and the private app are closed. The public app, original incompatible private checkpoint and new genuine matching checkpoint are unchanged. No public default, release or mainline code was modified by this experiment.

The sanitized evidence index is `SANITIZED-FINAL-INDEX.json`; detailed measurements are in `physical-timing-2/TIMING-RESULT.json` and `EXCLUDED-PHASE-GUARDS.json`. ROMs, saves, cache binaries, shader sources, screenshots, raw logs, environment details and APKs must remain outside published evidence.
