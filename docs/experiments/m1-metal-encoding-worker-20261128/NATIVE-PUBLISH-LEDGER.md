# Native publication validation: dependency and error tracking

Private source `6f6753994b3bb0c88165dd3a3ad777db12377aab` adds default-off `CARA_METAL_NATIVE_PUBLISH_LEDGER`. This is a proof for one complete `MetalGuestAuthority::Publish` call, not permission to skip later CPU reads, exports, presentation, flushes, captures or save checks.

## Why repeated checks can be shared

A queue-issued immutable proof identifies the queue lifetime, serial, exact command, writer, predecessors and validation object. Private factory tokens admit only the native writers with fresh own-command error buffers and callback-free retained-source destruction. Copying queue or writer identities is forbidden, and Track returns a const ticket. Exact command and receipt identities are checked again. A batch containing any generic or unsealed writer uses the entire original loop.

Eligible writers share a full original Status traversal only when they refer to the same exact graph. Every writer still receives its identity check, and every literal range receives its original Covers check. Each graph receives a full Status check before and after all range checks, before any authority map changes. Under the native factory contract, failure is absorbing. A failure between these checks poisons publication instead of publishing ownership. The bounded 32-entry graph table falls back to the original path when full; it never limits guest work.

No extra retained dependency DAG is added. Constructors capture immutable source summaries before mutable references can be cleared. Source dependencies must be from the same queue and earlier serials. This does not solve the broader pending-A/later-error-B problem for general deferred GPU reads; those boundaries retain their original checks.

## Closed validation gates

The actual portable helper and public headers passed their first successful component run. Actual authority.cpp was then linked against explicitly synthetic roots and a test-only friend shim. The real Publish loop retained 416 range checks while reducing 416 Status calls to two. A Pending-to-Failed transition at range 205 was caught before any authority map retained references. Mixed generic callbacks, graph identity, cross-queue and table-overflow fallback cases passed. Six negative compiles confirmed the private API boundaries. These are CPU contract tests, not injected GPU-fault proof.

Earlier staging failures remain in the local receipts: missing overlay include layout, a missing forward declaration, a stale independent-review path before child execution, and an actual-authority test link missing its test-only logging adapter. Successful component runs were not repeated.

The private Metal and OpenGL builds passed signing and JIT audits. One real 3,000-refresh M1 JIT replay at fixed guest CLK 100 passed selected same-renderer both-LCD pixels, state/ticks, required work and files against frozen and latest references. Native activation reported **56,655 publication batches and 12,062,610 original Status calls avoided**. All owned processes exited cleanly. This proves activation and selected correctness, not performance.

The scene is E. Gadd laboratory conversation, not the mansion Gate or fog transition. Cross-renderer upper-screen precision differences remain documented; exact upper-screen Metal-versus-OpenGL parity is not claimed.

## Performance decision

The one reviewed GL / Metal OFF / ON / ON / OFF / GL bracket completed with all six gates passing. It used normal boot through 3,000 refreshes, scoring 2,401–2,800, fixed JIT CLK100, all four timers, SDL sound, 1x, frame skip off, pacing, foreground QoS33 and the three previously accepted import fixes. Every next case started only after the previous case passed. The new ledger was the only Metal policy toggle.

| ms per refresh | GL first | Metal OFF1 | Metal ON1 | Metal ON2 | Metal OFF2 | GL final |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Whole-process CPU | 16.07855 | 17.98421 | 16.94652 | 17.25545 | 17.79108 | 16.25204 |
| Owner CPU | 9.01612 | 13.67437 | 12.97235 | 13.06152 | 13.58852 | 9.03168 |
| Frame mean | 16.60769 | 16.66442 | 16.66390 | 16.66528 | 16.66533 | 16.60763 |
| p99 | 17.20225 | 17.42263 | 16.90113 | 16.79671 | 16.81917 | 17.26700 |
| Worst | 17.89346 | 18.71258 | 18.45050 | 18.72171 | 18.56446 | 17.77183 |
| Worst rolling 120 | 16.67641 | 16.70545 | 16.68479 | 16.68453 | 16.68367 | 16.67736 |

Average process CPU fell **0.78666 ms/refresh (4.40%)**, from 17.88765 to 17.10098. Even the slower ON was 0.53563 ms below the faster OFF, exceeding the larger Metal repeat drift of 0.30893 ms. Owner CPU fell 0.61451 ms on average; retired instructions fell 7.517 million/refresh (5.67%). These are not added to whole-process CPU. Both ON runs reported exactly 56,655 batches and 12,062,610 saved Status calls; both OFF runs reported zero.

Frame tails do not establish a new tail win: p99 and worst mixed within their repeat variation. The largest ON worst frame exceeded the largest OFF by only 0.00913 ms, versus 0.27121 ms ON repeat drift. Capped frame means remained about 16.665 ms. This is CPU headroom, not higher FPS or a cold-shader fix. Full native exit0, empty owned groups, no forced cleanup, selected same-renderer both-LCD/state/work/files checks all passed. Both terminal composites were visually inspected and showed the same lab scene and lower-panel background.

Metal still uses about **0.936 ms more total process CPU per refresh than OpenGL** in this bracket (17.10098 versus 16.16529 average). The owner-thread gap is about 3.993 ms, but OpenGL does more work on other threads; that larger owner gap is not the total renderer overhead. Metal kernel CPU was 3.719/4.033 ms versus GL 1.850/2.099 ms, overlapping process CPU. Kernel and other-thread savings were not individually separated beyond their drift, so the entire gain cannot be assigned to a kernel or driver change.

Background services were observed, not stopped, as authorized. Their samples run from capture2400 through native exit rather than precisely the scored ROI and include unsampled process-lifetime changes. Both GL controls had more observed service activity than the Metal controls; ON2 also had more than the other Metal cases. Native performance-core fractions remained about 99%. This single bracket supports this private workload's CPU reduction, not statistical certainty or a universal renderer ranking.

The next evidence target is the remaining total CPU gap: compare unchanged submission/ownership boundaries and kernel-heavy nonowner work, without calling all owner-thread difference recoverable or moving the wait to another thread. No further runtime was launched in this step.

Independent result review recommends private-only enablement. ON1 has one thread absent at the final snapshot and a0.58018ms/refresh paired-thread residual; task/process CPU includes that work, but a precise nonowner-thread decomposition is not supported for that case. ON2 independently remains below both OFF process totals. Do not claim a paired-thread sum proves where every saved millisecond went.

Decision: `NATIVE-PUBLISH-LEDGER-DECISION.json` enables `CARA_METAL_NATIVE_PUBLISH_LEDGER=1` only in the private M1 performance preset. The preceding preset was archived. Source defaults, public apps, main and other platforms remain unchanged. The hash-bound independent result review is `native-publish-ledger-result-independent-review.json`.
