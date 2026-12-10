# M1 corrected ownership-query fallback cursor

Status: correctness PASS, predeclared performance gate NOT MET. Corrected query reuse remains OFF. Large control drift and observed host activity prevent a verified CPU gain; no intrinsic regression cause is assigned.

Packing and the previously validated 24-contract cache stay ON; the rejected
fragment cache stays OFF. Public defaults and installed apps are unchanged.
The [previous query implementation](m1-warm-query-proof-20261210.md) remains a
closed rejected result; its timing is not reused to claim this correction's gain.

## Remove the repeated search without removing checks

Measured source `4b36cd0e` allows the original query loop to consume a call-local
const region-map iterator. The eligible-query preflight already found that exact
first overlapping node. Both early and late fallbacks now pass that position
instead of calling lower_bound and finding the previous overlapping node again.
These duplicate searches existed in the experimental query-reuse path; the retained original-query baseline already used one search.
No cursor is stored across calls or map mutations, and no callback intervenes
between its search and fallback consumption. CheckLane, range validation, every
Covers/Status call in the fallback, original short-circuit errors, ordered ranges
and strong writer leases remain. The independent oracle still performs its own
search. The sealed graph contract and before/after graph checks are unchanged.
No queues, GPU work, guest timing, shader or buffer budget were changed.

The corrected component compiled once and passed OFF then ON on the physical M1
with Metal API validation. It checked a pending 64-stripe GPU compute copy, exact
source/gap bytes, partial guest overwrite, unsealed generic validation/failure,
clipped previous intervals, ownerless gaps, empty/invalid bounds and Covers-failure
short-circuit behavior. Actual prepared-cursor uses were 0 OFF and 5 ON. These are
authored component compute copies, not game draws or performance evidence.

One actual Luigi correctness replay then checked 244,771 reused queries against the
complete original independently searched query: zero mismatches. It witnessed
6,248,856 prepared fallback calls and 6,738,398 total searches. Subtracting 244,771 oracle
searches leaves 6,493,627 production searches, exactly 6,248,856 fallbacks + 244,771 reused
graph queries. That proves one production search per successful nonempty query;
it does not translate the eliminated searches into CPU milliseconds.

All 3,001 state/work ledger rows, persistent guest bytes and selected upper/lower
LCD captures at 800/1600/2400/3000 matched the retained Metal control. Current reads
remained 3,114,508 ranges / 21,441,703,910 bytes, with 43,435 input uploads / 94,568,960 bytes.
The oracle and fine counters are excluded from quiet timing.

## One matched timing bracket

G1 OpenGL / O1 Metal original / S1 corrected query+cursor / S2 corrected query+cursor /
O2 Metal original / G2 OpenGL. Packing/cache24 ON throughout Metal, fragment cache OFF.
JIT, guest CLK 100%, all four timers, SDL sound, 1x, pacing 100%, frame skip OFF. Fresh private local
shader caches; private driver warmth unknown. Normal boot for 3,000 refreshes with nineteen A presses:
title, intro and Gadd lab, not a full mansion Gate traversal. Source/runner/release and
component/oracle prerequisites were bound before the first quiet native. Stop
first failure, no automatic retry. All six natives exited 0/reaped unforced, owned
groups empty and original installed app data unchanged.

Warm 2401-2800, milliseconds per refresh:

| Case | Process CPU | Owner CPU | Mean | p99 | Worst | Slowest120 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| G1 | 19.537 | 10.123 | 18.262 | 45.788 | 64.812 | 19.574 |
| O1 | 20.473 | 15.233 | 18.105 | 21.912 | 28.463 | 18.812 |
| S1 | 22.639 | 16.519 | 22.511 | 40.743 | 65.497 | 29.876 |
| S2 | 23.928 | 17.215 | 19.827 | 28.801 | 31.533 | 20.810 |
| O2 | 27.086 | 19.585 | 35.473 | 64.779 | 112.343 | 41.356 |
| G2 | 18.782 | 9.739 | 17.891 | 47.038 | 84.057 | 18.808 |

Primary processCPU closest margin: -3.454493 ms/ref; OFF drift: 6.612328. Primary beyond-drift pass: False. Native wall or lifetime CPU support: False. Guarded regression: True.

Native launch-to-reap and lifetime processCPU seconds:

| Case | Native wall | Lifetime CPU |
| --- | ---: | ---: |
| G1 | 67.057 | 58.849 |
| O1 | 55.868 | 56.999 |
| S1 | 58.904 | 58.134 |
| S2 | 60.009 | 64.655 |
| O2 | 88.753 | 75.648 |
| G2 | 74.633 | 63.709 |

Accepted complete policy-window sample means within the warm window:

| Case | Samples | Queue ms/sample | Arena ms/sample |
| --- | ---: | ---: | ---: |
| O1 | 360 | 0.000000 | 0.000000 |
| S1 | 360 | 0.192287 | 0.000000 |
| S2 | 360 | 0.000000 | 0.000000 |
| O2 | 360 | 11.468494 | 0.000000 |

These fields are already per-sample means. Coverage is reported rather than
extrapolated to unobserved frames; they do not cover every driver/GPU wait. CPU,
wall, owner CPU and GPU intervals overlap and are not added. Raw task counters recorded 120.36-121.42 million instructions/ref ON versus
123.69-128.00 million OFF. A lower instruction count is not substituted for the
CPU gate. No universal title, cold-driver,
GPU-utilization or scheduling attribution is made.

Correctness checks passed within each renderer. The retained cross-renderer color
and flat lower-screen clear-color differences remain; no exact OpenGL/Metal pixel
parity is claimed. This benchmark compares the CORRECTED query+cursor path against
the original query, not the cursor's isolated marginal cost against rejected17fd.

## Host observations and limits

The OFF controls drifted from 20.473 to 27.086 ms processCPU/ref; ON was 22.639/23.928.
This does not establish either a gain or a clean causal performance effect. The
predeclared gate also detected a late-window maximum regression; its receipt is
retained rather than waived. The O2 OFF control accumulated 11.468 ms/sample of
queue-capacity waits, versus 0 OFF in O1 and 0.192/0 ON. Thus this comparison cannot
claim that queue pressure was eliminated by the cursor correction.

Retained before/after host observations showed variable load averages roughly 12-18
around the Metal cases, with fileproviderd, iCloud/CloudKit, WindowServer, node and
WebKit activity. These are snapshots, not refresh-correlated samples or proof of
which process caused the O2 stall. No daemons or unrelated apps were signalled.
No automatic timing rerun or looser gate followed. Do not promote merely because
one ON result is below the disturbed O2 control. The structurally verified cursor
fix remains available in the disabled experimental path.

## Evidence and disposition

Local `outputs/cara-m1-query-fallback-cursor-20261210/FINAL-GATE.json` binds source,
component, whole-query oracle, exact cursor incidence and the ONE quiet bracket's
CPU/frame-tail/wait analyses. Reviewed scripts and hashes are in `repro/`. They
need the retained local helpers, authentic console config and installed-app
manifests. `tests/run_metal_query_graph_test.py --build-dir /path/to/native-build`
reproduces the focused component against that build; established app exclusion
and owned-job monitoring still apply.

Exact measured products are retained at
`/Volumes/Fast/GPT/cara-m1-private-byte-output-20261209/frozen-m1-query-cursor-4b36cd0e`.
Later docs/private-selector commits are not a new measured binary. Packing and
cache24 remain ON; fragment reuse stays OFF. No public app installation or main
promotion is implied by this research branch. No quiet retries or alternative
queue/cache settings followed this comparison.
