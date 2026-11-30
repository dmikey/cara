# M1 published-output reuse: safe activation, CPU gain not established

Keep published-buffer reuse OFF. The six-case bracket passed selected correctness and clean shutdown, and both ON runs reused actual Metal buffers more than 50,000 times. The conservative process CPU saving was only **0.1410625 ms per refresh**, below **0.99853 ms** repeat drift. That does not establish reliable CPU headroom or justify enabling the pool. Do not repeat this route or sweep pool sizes.

This was one private M1 normal-boot replay with JIT, fixed 100% guest CPU, all four guest timers, sound on, native resolution, frame skip off, pacing on and effective QoS33 for both renderers. Each case completed 3,000 refreshes; the scored window was 2,400–2,800. The scene is the **Gadd lab-intro cinematic**, not settled dialogue, the mansion gate or a fog-transition test. Existing accepted private fixes stayed on; rejected depth-staging reuse, heaps, worker and other closed routes stayed off. No public app or default changed.

## Complete CPU accounting

All CPU values below are milliseconds per guest refresh. Process CPU includes all thread lifetimes and can exceed elapsed frame time. User/kernel counters and owner/nonowner accounting are two different partitions: they must not be added together. The process task-clock user+kernel sum differs from the ledger process clock by at most 0.000039 ms per refresh in this bracket.

| Case | Process CPU | Process user | Process kernel | Emulation owner | Other threads, residual | Instructions/ref | P-core CPU |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| gl-first | 19.709 | 17.144 | 2.565 | 10.195 | 9.514 | 114.268 M | 91.3% |
| metal-off-1 | 20.342 | 15.236 | 5.106 | 14.973 | 5.369 | 126.574 M | 95.6% |
| metal-on-1 | 19.202 | 14.875 | 4.328 | 14.443 | 4.759 | 125.391 M | 96.1% |
| metal-on-2 | 20.201 | 15.464 | 4.737 | 15.048 | 5.153 | 125.680 M | 94.5% |
| metal-off-2 | 21.223 | 15.925 | 5.298 | 15.605 | 5.618 | 126.518 M | 94.8% |
| gl-final | 23.301 | 20.251 | 3.049 | 12.296 | 11.004 | 114.677 M | 91.0% |

The instruction-only gate did pass: the slower ON instruction count was **838,054.98 instructions per refresh below the better OFF control**, exceeding instruction repeat drift of **288,776.86**. That is a conservative reduction of about 0.66% of the better OFF count. It did not produce a reliable CPU-time result. The kernel-time margin was 0.369024 ms against 0.409324 ms drift; owner CPU and the all-lifetimes nonowner residual also failed their conservative gain gates. Scheduling counters do not establish why.

Even with reuse on, these Metal processes retired roughly 9–10% more instructions than the GL controls. Their process kernel time was 4.328–4.737 ms versus GL 2.565–3.049 ms. These totals do not identify a particular allocation, driver call or waiting thread. Do not infer that the reported zeroing traffic, resource residency or queue submission accounts for the entire remainder.

For the descriptive final pair, ON2 versus GL-final changed owner CPU by +2.751342 ms and nonowner residual by -5.850859 ms, for net process CPU -3.099518 ms. GL-first was faster, and ON2 exceeded it by 0.491973 ms. The full bracket therefore establishes no Metal-over-OpenGL CPU win. Choosing only the favorable final pair would misrepresent the controls.

## Frame tails

| Case | Mean | p50 | p99 | Worst | Worst refresh | Slowest rolling 120 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| gl-first | 19.494 | 16.693 | 52.201 | 275.703 | 2454 | 26.018 |
| metal-off-1 | 18.083 | 17.726 | 22.939 | 26.969 | 2729 | 18.463 |
| metal-on-1 | 18.170 | 17.750 | 23.569 | 26.985 | 2435 | 18.512 |
| metal-on-2 | 18.183 | 17.769 | 24.176 | 27.411 | 2469 | 18.736 |
| metal-off-2 | 19.104 | 18.367 | 27.135 | 31.575 | 2621 | 20.277 |
| gl-final | 19.734 | 17.275 | 63.829 | 116.305 | 2418 | 23.752 |

ON failed every declared conservative ON/OFF frame metric: mean, p99, worst and rolling-120. Metal ON was below both GL observations beyond the declared drift test for mean, p99 and rolling-120, but the Metal OFF controls already had similar tails. This cannot be credited to the new pool. The worst-frame GL comparison did not clear its much larger control drift. No shader-hitch cause or universal renderer win is inferred from these frame counters. The mean still exceeds 16.7 ms.

## Whole-process activation and memory limits

| Counter | ON1 | ON2 |
| --- | ---: | ---: |
| Requests | 63,771 | 63,771 |
| New backings | 16 | 16 |
| Physical-buffer reuses | 51,552 | 50,308 |
| Fresh-fallback exhaustion | 12,203 | 13,447 |
| Owned backing bytes | 3,424,256 | 3,244,032 |
| Explicit zeroed bytes | 10,055,915,664 | 9,250,372,816 |
| Command registrations | 104,763 | 98,140 |
| Auxiliary uses retired | 104,749 | 98,129 |

Both ON cells had zero declined requests, poisoned generations and counter overflow. All 16 slots were used; own backing remained 3.424 MB and 3.244 MB against a 32 MiB own-backing cap. The 10.056 GB and 9.250 GB zero counts cover the whole run; they are not measured memory-bus bandwidth or ROI traffic. Exhaustion does not tell us whether a slot was held by authority, CPU export, an image cache, in-flight GPU work or an incompatible length. It is not evidence to increase the pool.

The footer proves cumulative whole-process activation only. It does not prove how many reuses occurred in the scored window or attribute a CPU saving per reuse. Own-backing accounting excludes command, predecessor and validation graphs, caches, fresh-fallback allocations and total RSS. The footer is emitted before final lane abort cleanup; retired-use counts are not a post-drain empty-registry certificate. Original queue and native shutdown checks remained in force.

## Correctness, failed fixtures and provenance

All six cases exited 0, left empty owned process groups and required no forced cleanup. Selected same-renderer LCD pixels at 800/1,600/2,400/3,000, complete observed guest state/ticks/work and guest SDMC files matched frozen controls. Existing cross-renderer pixel differences remain. Root visually reviewed actual GL-first and Metal-ON1 frame 3,000 after closure: both show the expected chalkboard/friendly-ghost/Gadd-desk intro and uniform purple lower screen. This is a selected-frame visual check, not continuous or cross-renderer pixel-perfect proof. The original installed-data inventory matched before and after: 96 entries and 16,721,887 regular bytes across two deduplicated roots, without ROM-byte exclusions. These are selected replay checks, not a library-wide compatibility claim.

Every scored window (refreshes 2,400–2,800) retained 278,153 draw requests, 4,782 command lists, 4,782 display transfers, 3,985 texture copies and 6,376 fills, with zero CPU vertex draws or skipped draws. The pool retains explicit logical leases through writer/exporter/cache/batch/observer references and exact GPU-command obligations; full requested zeroing, copies, guest timing and original validation remain.

The component history is preserved rather than hidden: attempt1 passed real production-header syntax checks, then failed fixture compilation on an ARC reference qualifier. The corrected fixture attempt2 compiled and passed OFF, but ON reached the unchanged 15-second timeout. No runtime location was observed in that unflushed ON log; source inspection and the SDK documented a definite 65-uncommitted-command capacity hazard. The fixture-only attempt3 completed each real blit while synthetic pending proofs held the logical registry, kept the original queue cap/deadline and passed 643 checks across 21 ON cases. The prior successful header/OFF checks were reused. Actual production Poll was not executed by those synthetic adapters.

The authentic engine commit is 2106b8ea8bb2f9ca9e8812ee70de6112a3979505, parent 680a138. It changes exactly the two lane files and new helper. Both actual binaries contain new fingerprint 8503926d…; original GPU libraries are byte-identical and CPU JIT is on with shader JIT off. The full previous app, GL binary, audits and header were archived before applying source. This was a private engine integration, with no old-fingerprint save loaded, seed acquired, installed app updated or default changed.

Raw ROM/cache/state/screenshot/user-data evidence remains private. The public archive keeps the isolated patch, exact helper, source reviews, fixture corrections and sanitized gate/build/case summaries with hashes. All six controls stay in the record; no repeat, pool-size variant or promotion follows from this result.
