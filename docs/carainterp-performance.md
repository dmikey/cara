# CaraInterp on Apple Silicon

31 December 2026 · M1 Mac mini · macOS 27.3 (26C62) · AC power

## What is in main

The integration snapshot is **0875a6b8**. The report tracks code integration separately from store releases, private diagnostic builds and hardware qualification.

- The app calls the engine CaraInterp. Existing backend identifiers, configuration, attribution and save formats are preserved.
- Same-address ARM/Thumb mode changes return to the decoder. A regression case that previously charged 68 ticks now stops at four. Inactive diagnostic checks leave the common block transition path. Registered observers continue to see changes in sampling and trace state.
- Overlapping macOS ROM warmups request each learned page once. Sixteen consecutive two-page hints now request 17 pages in nine reads, down from 32 pages in 16 reads. This saves 960 KiB of requested reads in the fixture. An isolated one-hint workload sees no reduction. The worker retains the 2 MiB upper bound, file identity checks and ordinary demand reads. The file test and 20,000 randomized coverage cases passed.
- The native replay comparison tool checks both scripts, settings, all four timer percentages, every guest ledger column, skipped draws, clean shutdown and exact stacked images before printing CPU and frame times.

## Execution and ownership

| Component | What runs there | Boundary |
|---|---|---|
| CaraInterp | Static C++ handlers, chaining and scheduler checks | Keep the live timer check, interrupt opportunities, mode and invalidation checks, single-step and fault behavior. No runtime native code generation. |
| ARM64 and NEON | Dependent arithmetic, addresses, native condition flags and short pixel groups | Preserve flag, carry, shift-zero and memory order. Only vectorize independent lanes. |
| Metal Render | Native PICA draw encoding and bounded render groups | Compare renderers at fixed resolution and input. Retain the GL and GLES references while testing native Metal. |
| Metal Compute | Tiling, texture decode and depth import/export kernels | Batch when the output remains on the GPU. Guest reads require completed, visible data. |
| Unified memory | Shared Metal upload pages and immutable inputs | Retain allocations until command completion. Compare the full source before reuse and account for both row pitches. |
| Background workers | Learned local file reads and preparation of reusable assets | Keep file position, guest-visible reads and event timing independent of speculation. GL source linking in this test still runs at startup. |

GPU peak arithmetic rates cannot predict the time to consume the next ARM result. A dependent shift needs a few native instructions. A compute dispatch adds encoding, scheduling and visibility costs. Measure the whole interval through first use, including any wait. Shared physical memory reduces opportunities for redundant copies but does not remove ordering requirements.

### CPU defaults and evidence

The indexed Mac trials used the four-core no-JIT backend, 20-byte decoded records, eight ways, 32,768 cache entries, normal unconditional dispatch, ALU operands, tick buckets, live chain budgets and RAM bursts. ALU pairing was off in these manifests. Apple's shared policy enables pairing on the iOS route and sets 32,768 entries at 6 GiB or more unless overridden. Existing relative dispatch remains optional.

A block loop with one, 16 or 31 destinations improved from 6.60, 6.93 and 6.93 to 5.66, 6.01 and 5.98 ns per block with inactive observers bypassed. All 18 synthetic comparisons favored the change. An extra primary-successor shortcut in a separate prototype had Kirby p99 of 19.925 ms with 12 refreshes over 20 ms. It stayed out. Keep SVC, timer and poisoned-entry checks intact.

Kirby refresh 1200 made 617,249 no-carry shifts versus 125 at 1201. Of 287.64 million no-carry shifts over the sampled route, 196.91 million served arithmetic and 90.73 million served memory addressing. LSL by zero or two accounted for 99.42% of the latter. Those counts explain the choice of experiment. They cannot establish elapsed time saved.

The indexed ARM64 execution routine measured 51,804 bytes at aa2e729e and 51,772 at 37fc1a10. Both contained 434 static stack loads and 185 post-increment dispatch tails. Clang retained an outlined operand helper at 20 call sites. The common nonzero LSL path shortened from 16 instructions to nine, LSL zero grew from eight to nine and nonzero ASR/LSR went from 19 to 17. The helper computes both right shifts and selects one. Data-dependent register shifts, RRX and special encodings retain the reference path.

Both indexed and relative suites passed 22,000 ARM/Thumb differential cases, 23,040 shifted ORR value, flags, PC and tick checks, 480 memory and writeback cases across ten handlers, 4,224 scalar double cases including MMIO, and cache, mode, budget and invalidation tests. Optional pair tests reporting zero selections provide no evidence for those fused paths. iOS stock and A15-tuned objects compiled. These object checks preceded integration of the private iPad test build.

## Replay protocol

The baseline c336bcaf includes learned reads. aa2e729e adds the mode guard and observer optimization. 42fb3744 adds shifted memory addressing and unsigned subtraction. 37fc1a10 also changes arithmetic shifts. These are source identifiers of the benchmark builds. The shared private native Release harness adds diagnostic recording, script controls and raw captures to the production interpreter. It uses guest-time limiting with bounded interactive pacing disabled. The runs below use the original 128-program Mac archive policy.

OpenGL 4.1, 1× internal resolution, hardware shaders, speed limit and all four guest timers at 100%, adaptive skip off, no skipped draws, swap interval zero, fixed RTC, SDL2 audio, stretching off. Exclude the first 300 refreshes and final boundary from timing. Process and emulation-thread CPU are deltas divided by refresh count. Wall percentiles use nearest rank. Peak memory is process lifetime footprint. Thermal samples were nominal. Nonzero callback buffers indicate audio activity. They do not establish sample equality, underrun freedom or perceived sync.

The Kirby script covers 1,652 rows and images 300, 835, 1493 and 1651. The Link walk and Mario Kart 7 A-button sequence cover 3,002 rows each and images 300, 950, 1500, 2200 and 3001. Each image compares all 3,072,000 RGBA bytes including both LCDs and borders. Same-game inputs and all recorded guest columns matched across the table, including ticks, graphics work, skips and four core PCs. Checkpoints sample screen output. The ledger cannot certify every register, event, intermediate frame or audio sample.

To check two matching private Mac diagnostic folders, run the following from the source root. Use the same game, starting save, cache, settings and scripted inputs. Keep the files local. The tool expects the raw native RGBA diagnostics and their settings and shutdown files.

```sh
python3 tools/compare_native_replay.py "$REFERENCE" "$CANDIDATE" --end 1650 --checkpoints 300 835 1493 1651
```

## M1 replay results

K is Kirby Planet Robobot, L is A Link Between Worlds and M is Mario Kart 7. First runs have no matching default Cara program archive. OS caches were uncontrolled. Warm runs share the same game-specific seed. Each row represents one run. Small differences need replication.

| Game | Cache | Engine | CPU ms | Emulation thread ms | Wall p50 / p95 / p99 / p99.9 ms | Worst ms @ refresh | >20 ms / longest streak | Hz | Peak MiB | Active audio / callbacks |
|---|---|---|---:|---:|---|---|---|---:|---:|---|
| K | first | c336bcaf | 7.745 | 7.261 | 16.671 / 17.399 / 19.721 / 60.300 | 236.36 @ 398 | 13 / 2 | 59.37 | 613.6 | 1546/1814 |
| K | first | 37fc1a10 | 6.976 | 6.549 | 16.668 / 17.356 / 17.854 / 65.031 | 235.52 @ 398 | 10 / 2 | 59.38 | 613.4 | 1547/1809 |
| K | warm | c336bcaf | 6.869 | 6.419 | 16.666 / 17.365 / 17.654 / 41.021 | 45.95 @ 1004 | 7 / 1 | 59.97 | 604.1 | 1531/1820 |
| K | warm | aa2e729e | 6.812 | 6.368 | 16.666 / 17.475 / 17.916 / 39.919 | 41.48 @ 1004 | 8 / 1 | 59.99 | 600.4 | 1531/1825 |
| K | warm | 42fb3744 | 6.789 | 6.324 | 16.668 / 17.339 / 17.697 / 42.757 | 46.75 @ 1004 | 7 / 1 | 59.97 | 601.2 | 1532/1825 |
| K | warm | 37fc1a10 | 6.782 | 6.328 | 16.668 / 17.380 / 17.672 / 38.193 | 44.77 @ 1004 | 7 / 1 | 59.99 | 600.1 | 1531/1825 |
| L | first | c336bcaf | 6.803 | 6.317 | 16.668 / 16.735 / 17.280 / 18.547 | 32.36 @ 1565 | 2 / 1 | 59.99 | 1252.7 | 2258/3247 |
| L | first | 37fc1a10 | 6.695 | 6.217 | 16.667 / 16.732 / 17.360 / 18.867 | 35.73 @ 1565 | 2 / 1 | 59.99 | 1256.7 | 2258/3259 |
| L | warm | c336bcaf | 6.828 | 6.329 | 16.668 / 16.786 / 17.487 / 18.590 | 24.66 @ 789 | 2 / 1 | 59.99 | 1251.4 | 2258/3277 |
| L | warm | aa2e729e | 6.803 | 6.306 | 16.667 / 17.015 / 17.543 / 17.674 | 21.21 @ 3000 | 1 / 1 | 59.99 | 1256.4 | 2264/3280 |
| L | warm | 42fb3744 | 6.857 | 6.339 | 16.668 / 16.810 / 17.530 / 21.817 | 29.18 @ 315 | 5 / 1 | 59.99 | 1255.7 | 2257/3280 |
| L | warm | 37fc1a10 | 6.670 | 6.189 | 16.667 / 16.900 / 17.446 / 17.675 | 21.30 @ 3000 | 1 / 1 | 59.99 | 1246.2 | 2258/3272 |
| M | first | c336bcaf | 7.035 | 6.508 | 16.667 / 17.307 / 21.563 / 90.629 | 204.81 @ 2205 | 35 / 3 | 59.27 | 666.1 | 2349/3240 |
| M | first | 37fc1a10 | 6.842 | 6.326 | 16.667 / 17.180 / 17.672 / 84.452 | 214.70 @ 2205 | 17 / 2 | 59.34 | 662.5 | 2347/3234 |
| M | warm | c336bcaf | 6.858 | 6.342 | 16.667 / 17.324 / 17.664 / 26.729 | 92.47 @ 2205 | 13 / 3 | 59.86 | 655.7 | 2332/3246 |
| M | warm | aa2e729e | 6.948 | 6.401 | 16.666 / 17.283 / 17.640 / 34.037 | 93.61 @ 2205 | 13 / 2 | 59.88 | 656.0 | 2329/3249 |
| M | warm | 42fb3744 | 6.727 | 6.228 | 16.668 / 17.179 / 17.664 / 30.799 | 79.06 @ 2591 | 18 / 2 | 59.87 | 663.2 | 2331/3250 |
| M | warm | 37fc1a10 | 6.845 | 6.321 | 16.668 / 17.068 / 17.452 / 26.925 | 86.07 @ 2591 | 9 / 3 | 59.86 | 653.6 | 2330/3246 |

### Hardware counters

Task deltas from refresh 2400 to 2800. Wakeups are totals across the window. Performance-core cycle share is a scheduling observation. Kirby ends before this sample.

| Game | Cache | Engine | M instructions/refresh | M cycles/refresh | P-core cycles | Idle / interrupt wakeups |
|---|---|---|---:|---:|---:|---:|
| L | first | c336bcaf | 40.705 | 17.194 | 98.86% | 3 / 869 |
| L | first | 37fc1a10 | 39.788 | 16.954 | 98.82% | 6 / 869 |
| L | warm | c336bcaf | 40.566 | 17.320 | 98.54% | 8 / 870 |
| L | warm | aa2e729e | 39.848 | 17.959 | 98.10% | 1 / 869 |
| L | warm | 42fb3744 | 39.839 | 18.019 | 98.46% | 1 / 870 |
| L | warm | 37fc1a10 | 39.731 | 16.890 | 98.69% | 10 / 871 |
| M | first | c336bcaf | 61.016 | 22.403 | 95.52% | 6 / 851 |
| M | first | 37fc1a10 | 59.576 | 21.678 | 98.95% | 5 / 876 |
| M | warm | c336bcaf | 59.388 | 22.275 | 98.69% | 1 / 845 |
| M | warm | aa2e729e | 58.164 | 22.042 | 99.01% | 7 / 858 |
| M | warm | 42fb3744 | 58.122 | 22.446 | 98.81% | 9 / 849 |
| M | warm | 37fc1a10 | 57.914 | 21.019 | 96.66% | 0 / 860 |

## Reading the results

Changing memory shifts in isolation reduced warm Mario CPU from 6.948 to 6.727 ms but raised Link from 6.803 to 6.857 ms. With both arithmetic and memory changes, Kirby, Link and Mario measured 6.782, 6.670 and 6.845 ms against 6.812, 6.803 and 6.948. The combined version had lower p99 on all three routes. The 0.44%, 1.95% and 1.49% CPU reductions are estimates from single pairs, sensitive to scheduling and run order. The previous engine already includes observer changes, which explains the small additional instruction reduction on Link. The shift commits on main are 2272be06 and e9daa30d.

A different experimental relative-dispatch harness showed a 4.5% Link slowdown from combining the shifts. Its other optimizations and code layout differ. Mac ALU pairs on the same indexed binary changed Kirby CPU from 6.651 to 6.712 ms and Link from 6.885 to 6.553 ms. Link retired 39.722 versus 39.537 million instructions, with 19.329 versus 17.457 million cycles. The small instruction change and much larger cycle change call for repeated measurement. Keep pairing unchanged.

### Where the hitches happen

Holding learned ROM hints constant, Kirby refresh 398 took 231.187 ms without a matching program archive. Creating 31 stages and linking 27 programs accounted for 198.580 ms. The earlier refresh 209 spent 412.045 of 458.168 ms in that work, outside the timed interval. With 128 programs cached, 398 still took roughly 25 ms even with zero program misses.

Later, refresh 1004 encountered eight misses, with 12.468 ms in stage creation and 17.133 ms in linking and binding. Expanding the archive from 128 to the 166 programs actually used brought that refresh from 45.412 to 16.357 ms. Refresh 925 fell from 41.408 to 16.657 ms. Prelink time rose from 896.607 to 1040.838 ms. The largest measured spike moved to 689 at 26.246 ms. No p99 benefit was established from that diagnostic pair.

Mario restored 76 programs, below even the original cap. Warm refreshes 2205 and 2591 still took 84.345 and 86.066 ms with 590 and 593 new draws. Investigate draw submission, texture preparation and host waits separately. Link's 1288 read fell from 8,132 to 23 microseconds in one run. Another baseline already read in 17 microseconds. Storage state matters and first reads remain exposed.

### Prior JIT and hardware context

Earlier private M1 replays with different experimental settings measured Link at 6.676 ms versus 5.851 with JIT and Kirby JIT at 3.858 ms. Link JIT retired 28.87 million instructions in an earlier matched 400-refresh window. These numbers describe the scale of the remaining work. They cannot give a controlled JIT ratio for the latest main.

The previous M1 Luigi native Metal experiment used JIT. Grouping up to 128 draws instead of the Mac policy of 64 reduced the mean interval from 30.958 and 29.902 to 26.136 ms, with identical Metal checkpoint bytes. Peak latency worsened to 1,437 ms and GL averaged 20.661 ms. Encoder starts fell from 21,107 to 14,720 for 817,957 draws in the instrumented runs. The pressure and visibility costs still need work. Leave Metal defaults alone.

A previous physical A15 iPhone SE run averaged 59.771 Hz with 21.999 ms p99. Refreshes 835 and 1493 need fresh mobile traces. The earlier M4 iPad Luigi floating-point experiment measured 13.110 to 12.919 ms process CPU in the active segment. Neither test exercised these new changes. The wired SE had an existing session, the newer phone was locked and the M4 was in use. Fresh 15, 30 and 60 minute unplugged measurements, energy per refresh, audio sync and extended save/restore and gameplay checks remain open. No new Pokémon run was made.

## Direct tests of host work

### Program archive

On Apple Silicon Macs with the atlas OpenGL renderer, the linked-program cap moves to 192 with the existing 32 MiB ceiling. Set `CARA_MAC_EXTENDED_PROGRAM_CACHE=0` to use the original 128-program file. The new archive has a separate suffix. An absent, malformed or stale expanded archive can seed from the validated original. The mobile limit and separable vertex archive stay unchanged. Both regular archive types are included in Mac storage accounting. Temporary files, unrelated files and symlinks remain excluded.

The uninstrumented cache policy recovered from a truncated expanded file, loaded 128 programs and grew to 166. The original stayed byte-identical. The same executable then reloaded the expanded archive and exercised the smaller override.

| Kirby | Original override | Expanded reload |
|---|---:|---:|
| Program links | 128 | 166 |
| Startup link time, ms | 997.244 | 1100.761 |
| Refresh 925, ms | 50.995 | 16.647 |
| Refresh 1004, ms | 56.843 | 15.948 |
| Worst measured refresh, ms | 56.843 | 27.773 |
| Refreshes over 20 ms | 8 | 2 |
| p99, ms | 17.980 | 17.448 |
| Peak memory footprint, MiB | 604.28 | 605.30 |

The initial growth run peaked at 616.13 MiB. The expanded archive occupied 3,925,220 bytes, versus 3,171,378 originally. Link loaded 32 entries twice and created no extra file. A separate project reported synthetic M1 GPU activity around this period. Its precise timing is unknown. Treat these samples as directional and rely on the matching shader-miss diagnosis for attribution.

### Texture decode on the emulation thread

The native GL host samples the calling thread's CPU after RunLoop. LoadGLBuffer synchronously decodes eligible ETC rectangles before upload. In the initial whole-route test, Kirby emulation-thread CPU increased from 6.239 to 6.390 ms per refresh and Link from 5.964 to 6.353. This includes the whole emulation loop. Across the ten eligible Kirby refreshes alone the owner total fell from 127.106 to 125.047 ms. Across nine eligible Link refreshes it rose from 59.573 to 61.661 ms. The checker verified 2,056,128 pixels. The whole-route differences are much larger than those eligible-window deltas. Direct thread timing is necessary before assigning the difference to decoding.

The follow-up compared the actual thread ID for every eligible decode with the replay owner's ID. All 101 Kirby calls and 135 Link calls matched. Timing surrounded only decoding, with scalar and NEON alternating first on the same source. The scratch target and original buffer were compared after timing.

| Run | Total pixels | Scalar thread ms | NEON thread ms | Scalar / NEON ms after warmup |
|---|---:|---:|---:|---:|
| Kirby | 956,608 | 8.173 | 0.533 | 4.895 / 0.318 |
| Link | 1,099,520 | 9.387 | 0.577 | 0.345 / 0.028 |

These are sums across all eligible calls. Kirby refresh 398 alone saved 2.418 ms of thread work. Faster decoding can help burst latency while barely moving the average. The earlier whole-route measurements alone were insufficient to reject the decoder.

### NEON color conversion

A diagnostic counted 626 actual YUV420 conversions, two on each of 313 active Kirby refreshes, with zero conversions on Link. The scalar color math used 212.309 of 263.464 ms. The candidate computes eight pixels across two rows at a time, reuses chroma, and leaves rotation, packing, memory access order and completion signaling intact. Other formats and incomplete blocks retain scalar conversion.

The sanitizer oracle checked 30,000 strips covering 75,955,096 pixels, 61,652,304 eligible. The permanent 4,096-case test covers coefficient ranges, guarded tiles, odd heights and partial widths. A single binary replayed scalar, NEON, NEON, scalar with exact guest ledgers and raw checkpoints.

| Mean over both orders | Scalar ms | NEON ms |
|---|---:|---:|
| Active emulation thread | 11.618 | 11.027 |
| Active process | 12.124 | 11.558 |
| Idle neighbor emulation thread | 1.295 | 1.380 |
| Whole-route process | 6.714 | 6.687 |

The active thread saved 0.576 and 0.606 ms in the two comparisons. Full-run p99 changed from 17.923 to 20.094 ms and 17.650 to 17.656 ms. The first vector run had a 54 ms active outlier and five late idle stalls. The other three runs had no such idle stalls. The gain is in CPU time on conversion-heavy refreshes. Frame pacing remains an open issue.

### Other experiments

- A separate immediate-operand return grew the indexed executor from 51,772 to 52,196 bytes. Link instructions fell from 39.731 to 39.486 million but cycles rose from 16.890 to 17.432 million. Kirby p99 reached 22.246 ms. Keep the shared helper.
- Reordering lazy flags preserved 262,144 differential states, 4,194,304 condition checks and 82 context transitions. The compiler retained both stores and expanded the executor by 3.8%, with 338 dispatch-table page relocations versus 38. Dropped before gameplay.
- Private relative dispatch fused an ASR by six, addition and byte load at 17.19 million observed sites. A synthetic mapping exposed an alias fault. Preserving the intermediate register write passed 200,000 alias, ordinary and fallback cases. Process CPU fell from 6.685 to 6.336 ms and 6.622 to 6.431 ms with reversed order. Counted executions include repeated visits to the same sites.
- An immutable shared Metal upload replaced a second packed CPU snapshot. Both implementations passed 18 GPU readback, cancellation, eviction and shape cases each. A synthetic cache sweep reduced peak footprint from roughly 31 MB to 18 MB. Hits took slightly longer and no gameplay improvement has been verified. Keep the existing Metal cache.

## Combined check

The e59b7bb5 CPU, learned file warmup, expanded archive and YUV conversion ran together in the diagnostic Mac host. The following are individual warm runs. All guest rows and raw screen checkpoints passed. The clock target is 100% and skipping is off. Long refreshes remain visible.

| Route | Process ms | Emulation thread ms | Wall p99 ms | Peak ms @ refresh | Over 20 ms | Peak MiB |
|---|---:|---:|---:|---|---:|---:|
| Kirby | 6.592 | 6.096 | 17.616 | 49.162 @ 398 | 6 | 602.55 |
| Link | 6.652 | 6.162 | 17.342 | 24.795 @ 2450 | 2 | 1253.88 |
| Mario Kart | 6.906 | 6.351 | 17.691 | 76.700 @ 2205 | 21 | 659.44 |

The Kirby combined run restored 166 pairs. Refreshes 925 and 1004 stayed near cadence at 16.651 and 16.382 ms. Refresh 398 remained a spike at 49.162 ms, including 36.88 ms on the owner thread. Link used 32 cached programs and Mario Kart used 76.

### Pairing repeatability

Using one binary, round A ran off then on in Kirby and on then off in Link. B reversed each order and C repeated A. Each run restored the original archive. Values are times per refresh in ms. A negative change favors pairing.

| Route | Round | CPU off | CPU on | Change | Emulation thread off | Emulation thread on | p99 off | p99 on |
|---|---|---:|---:|---:|---:|---:|---:|---:|
| K | A | 6.651 | 6.712 | +0.92% | 6.207 | 6.250 | 17.734 | 17.680 |
| K | B | 6.820 | 6.782 | -0.56% | 6.329 | 6.307 | 17.795 | 18.164 |
| K | C | 6.739 | 6.895 | +2.31% | 6.288 | 6.428 | 17.978 | 17.635 |
| K | Median | 6.739 | 6.782 | 0.918% | 6.288 | 6.307 | 17.795 | 17.680 |
| L | A | 6.885 | 6.553 | -4.82% | 6.343 | 6.088 | 17.599 | 17.511 |
| L | B | 6.748 | 6.816 | +1.00% | 6.225 | 6.326 | 17.559 | 17.561 |
| L | C | 6.500 | 6.763 | +4.04% | 6.010 | 6.253 | 17.428 | 17.546 |
| L | Median | 6.748 | 6.763 | 1.005% | 6.225 | 6.253 | 17.559 | 17.546 |

The median of the three within-round changes differs from the change between median times. Link's initial 4.82% reduction reversed in both repeats. Keep the platform policies unchanged.

## Isolated Apple Silicon work

### Synchronous texture upload

The Mac atlas path now uses the same aligned ETC1 and ETC1A4 NEON implementation as iOS. Partial blocks and unsupported layouts use the general decoder. An address and undefined-behavior sanitizer test matched 14,482,784 texels in 20,000 rectangles. The following matched warm runs compare the combined build with one replacement rasterizer object.

| Route | Process ms before → after | Emulation thread ms | p99 ms | Peak ms |
|---|---|---|---|---|
| Kirby | 6.592 → 6.478 | 6.096 → 6.045 | 17.616 → 17.626 | 49.162 → 33.435 |
| Link | 6.652 → 6.915 | 6.162 → 6.404 | 17.342 → 17.605 | 24.795 → 53.633 |

The Link peak was at refresh 1565, outside the eligible uploads. Only 11.365 ms of the 53.633 ms was CPU time on the emulation thread. The reason for the wait is unknown. The direct measurements support a local reduction in synchronous work. This comparison supplies no general game speedup estimate.

### Fusing a shifted ADD with a byte load

One Kirby census selected the pair 14,602,137 times and found no slow-page accesses. Both iOS and macOS emitted a shifted AArch64 ADD with ASR #6 and a byte load in the same handler. The direct path keeps the temporary store before reading the byte because the test mapping can alias register storage. A missing page takes the original ADD entry, leaving the next handler responsible for MMIO or faults. No code is generated at runtime.

The initial experiment ran an unchanged control, disabled, enabled, enabled, disabled and an unchanged control. Mean process CPU was 6.767, 6.820 and 6.714 ms for control, disabled and enabled respectively. Emulation-thread CPU was 6.335, 6.356 and 6.273 ms. The worst enabled refresh was 48.179 ms versus 44.432 in the controls. These results justify testing the final compiled layout independently.

### How to verify Motion on iPad

Private builds include a global Smooth motion preference in Display and Advanced. The regular build keeps Motion disabled. Both global and per-game Display menus offer resolution, texture filtering, supported anisotropy and screen scaling. Motion now follows the same resolution, scaling and filtering choices. Higher resolutions may leave less time for interpolation.

The large number on the performance bar is game FPS. A Motion reading in Hz requires a presented intermediate frame in the measured interval. It reports the total presentation rate. It does not imply that the game produced that many unique originals. See [Cara Motion](cara-motion.md) for the synthetic test protocol and limits. No physical gameplay cadence or battery improvement is claimed.

## Learning from repeated play

The offline [profile tool](../tools/carainterp_profile.py) takes snapshots from the native diagnostic host. Run it on your own computer. Use the same private profile directory and the same revision values to evaluate a later snapshot.

```sh
python3 tools/carainterp_profile.py "$TRAIN" "$PRIVATE_DIR" \
  --game-revision "$CONTENT_AND_UPDATE_ID" --engine-revision "$BUILD_ID" --hardware "$DEVICE_CLASS"
python3 tools/carainterp_profile.py "$HOLDOUT" "$PRIVATE_DIR" \
  --game-revision "$CONTENT_AND_UPDATE_ID" --engine-revision "$BUILD_ID" --hardware "$DEVICE_CLASS" --evaluate
```

Use a content revision including updates and modifications, an exact build identifier including compilation options, and a hardware identifier including SoC and OS. The caller supplies those identities. The key also includes the diagnostic source fingerprint, record size, cache size and enabled execution options. The block digest includes the core, mode, address, complete available guest instruction bytes and decoded opcode sequence. Partial source records are ignored. The file stores up to 256 block digests and decaying counts, with an integrity check and atomic replacement. Keep original snapshots private. They include guest bytes and addresses. The summary file is also intended for local use.

The tool returns matched block counts and execution weights. It never loads executable code, guest addresses or dispatch pointers into the app. Cara does not yet consume the files at launch. A runtime consumer would need to check the live decode, guest mode, invalidation and handler constraints again before treating any match as a hint.

Two fixed-script runs per game used the same game content, engine and device. Training used the leading and final snapshots of the warm run. Evaluation used the separate first-run final snapshot. Replay determinism makes these optimistic estimates for returning to the same scene.

| Route | End blocks already seen in leading snapshot | End matches on replay | Matched executions / resident executions |
|---|---:|---:|---:|
| Kirby | 46 of 128 | 128 of 128 | 149,335,639 / 250,728,281 (59.56%) |
| Link | 119 of 128 | 128 of 128 | 71,666,281 / 210,409,040 (34.06%) |

Only resident blocks are counted. Evicted code, time spent inside a block, work outside the CPU core and guest instructions collapsed inside a loop all limit interpretation. The leading and final snapshots are cumulative, so their overlap is descriptive. A different route or save would provide a stronger prediction test.

### Candidates for static specialization

These are independent estimates in millions of block-weighted occurrences from sampled resident code. They overlap and cannot be added. A count does not establish that every site executed.

| Candidate | Kirby | Link | Mario Kart |
|---|---:|---:|---:|
| ADD and SUB sharing both inputs | 24.13 | 0 | 2.39 |
| Immediate AND and independent MOV with LSR | 21.68 | 0 | 3.54 |
| Immediate load and independent immediate ADD | 11.09 | 0.82 | 4.97 |
| Two independent immediate byte loads | 7.27 | 0 | 2.39 |
| Register MOV pair | 3.08 | 2.45 | 0.72 |

A shared-input sum and difference must read both operands before either destination can overwrite them. A memory pair must fall back before its first externally visible change when ordinary memory cannot be guaranteed. The 5–10%, 15–25% and 30% CPU reductions are separate engineering targets. No combination of these counts proves any of them.


## Final static handler and block transitions

In a separate test of the production handler with the diagnostic switch and counter removed, Kirby ran the control first. Link ran the candidate first. One pair per title offers limited precision.

| Replay | Process CPU ms | Emulation thread ms | Wall p99 ms | Worst ms |
|---|---:|---:|---:|---:|
| Kirby control | 6.721 | 6.292 | 17.769 | 48.002 |
| Kirby ASR pair | 6.665 | 6.226 | 17.692 | 43.710 |
| Link control | 6.569 | 6.068 | 17.477 | 47.213 |
| Link ASR pair | 6.525 | 6.034 | 17.348 | 21.091 |

The indexed handler added 23 static instructions to the Mac executor. Its successful path used 25 instructions including operand access, one stack-relative page-table reload, no stack stores and one dispatch on both iOS and Mac. In Link the 2400–2800 window retired 39.773 versus 39.668 million instructions per refresh. A control spike inside that window complicates interpreting the cycle totals.

The block cache can retain an incoming pointer to a block that was invalidated. Previously the interpreter incremented a counter and adopted that target before checking whether any instructions remained. This could overcount a block or leave a stale link after a replacement moved. The regression test reported six errors with secondary linking on and off. The fix checks validity before charging the edge. It passed all six cases, including a running self-loop invalidated by a memory-mapped read. There was no evidence that stale instructions executed.

### Combined verification

The combined CPU, block invalidation, texture, color conversion and shader archive changes matched the original scripts, all 4,654 guest ledger rows, and all nine raw dual-screen checkpoints with nominal thermal samples, nonzero audio and zero skipped draws. Both games used the same shader seeds as the preceding integrated comparison.

| Game | Process CPU ms | Emulation thread ms | Wall p99 ms | Peak ms | Footprint MiB |
|---|---:|---:|---:|---:|---:|
| Kirby | 6.711 | 6.221 | 17.628 | 35.611 | 606.2 |
| Link | 6.863 | 6.347 | 17.606 | 80.359 | 1253.5 |

Kirby was slower than the preceding ETC run and Link was faster on average. Link refresh 531 used 39.353 ms on the emulation thread and 46.050 ms across the process. The earlier two runs took under 17 ms wall time at the same point. Investigate this outlier independently. The combined test establishes correctness for the sampled routes. It cannot establish a combined speedup.

### Experiments held back

- ALU pairs with both shift counts equal to zero removed five instructions from the specialized path. Median CPU rose from 6.674 to 6.684 ms and p99 from 17.631 to 18.455 ms compared with ordinary pairing.
- CMP immediate with EQ and CMP register with HI used two existing dispatch slots. ARM64 emitted a direct test of Z and CSET HI while retaining full guest NZCV. All 9,072 checks per mode passed. Kirby CPU rose from 6.694 to 6.816 ms, Link fell from 6.624 to 6.545 ms and Link p99 worsened from 17.358 to 17.597 ms.
- A separate adaptive experiment promoted only eligible pairs after 1,000 block exits. The test included a block that remained inside a chain, disabled optimization, a same-address ARM/Thumb mode change, invalidation and fresh decode. At the end of Kirby, 45 slots were promoted. Link had no resident eligible slots. Kirby CPU measured 6.932 ms and Link 6.692 ms, higher than 6.665 and 6.525 ms in the static trial. The adaptive build also contained accounting changes. Its Mac executor had 338 dispatch-table page references versus 38 in the static version. This is a code layout warning. The data do not isolate the cost of learning.

### Further CPU checks

Resetting heat on ARM/Thumb slot reuse preserved all sampled guest rows and LCD checkpoints. Kirby process CPU changed from 6.407 to 6.445 ms and Link from 6.871 to 6.863 ms. Link refresh 531 took 16.704 and 16.720 ms in these two runs. The earlier stall did not recur here.

A private shared-input ADD/SUB pair reduced average process CPU by 2.44% in Kirby and 3.16% in Mario Kart in one comparison each. Mario Kart's worst refresh rose from 73.24 to 95.91 ms at 2205, including an increase in emulation-thread CPU from 72.53 to 91.66 ms. Its retired instruction count fell by only 0.067%. Repeat with interleaved controls before drawing conclusions.

### A15 phone under load

An iPhone SE (third generation) running a diagnostic build with the ab919ee5 engine presented all 3,000 Luigi refreshes at 41.01 Hz on average while charging. The emulation thread averaged 19.874 ms per refresh. Wall p99 was 33.661 ms and the worst refresh took 1,338.618 ms. All 25 timing, draw and swap windows matched the historical route. Both LCDs matched byte for byte at 2399 and 3000, though the lower screen was uniform. Audio underruns affected 1,586 of 4,684 callbacks. Thermal state reached serious by refresh 2520. A repeat followed a different save route and was stopped while hot. These results do not establish a speedup or sustained full speed.

In the interval containing the worst stalls, draw submission averaged 19.05 ms. Later, at 2401–2760, uploads averaged 5.76 ms including 5.69 ms in texture subimage calls. Test exact vertex upload reuse separately from prepared index caching. The binary includes NEON instructions in ETC and Y2R. Per-game execution counts remain unknown.

### iPad Display and Motion

A delayed picker action used a reference to expired stack storage. AddressSanitizer reproduced the fault. The fixed action retains its writer. A host test exercised 2,304 combinations of resolution, texture filtering, anisotropy, output scaling, three LCD toggles and Motion. This checks saved values and callback lifetimes. It does not test physical taps or rendered appearance.

The private presenter now keeps the full-resolution color atlas and estimates motion on a native-resolution grid. A change in actual stereo layout breaks interpolation history. Stereo tests independently checked the forward and backward motion fields, midpoint and final seam from 1× to 4×. Removing each safeguard separately caused its corresponding test to fail.

The M1 synthetic scaling suite compared 81,969,024 pixels across 192 configurations against a CPU reference, requiring exact nearest samples and allowing one channel level for linear filtering. Median GPU times for the synthetic pan were 1.30, 4.87, 5.88 and 7.76 ms respectively. Earlier 4× samples exceeded the 8.33 ms display interval. These figures exclude physical iPad presentation, game load and thermal effects. Real geometry-derived vectors and sustained 120 Hz remain unverified.

### Stereo fallback and experimental NEON conversion

The iOS GLES fractional scaling fallback now repairs only linear samples spanning the top-screen stereo boundary. A host OpenGL check found 1,100 contaminated pixels corrected in 829,136 tested pixels. The repair did not run on mono, lower-screen or nearest output. Both iOS configurations compiled. Physical GLES cost remains unmeasured.

A private RGBA8 conversion uses NEON to reorder 8×8 tiled pixels and reverse component bytes. The general path handles overlaps and unsupported layouts. AddressSanitizer and UndefinedBehaviorSanitizer passed 72,808 differential cases with simulated memory. A15 assembly showed unrolled vector bodies without spills. Two functions grew by 700 bytes combined.

| Synthetic RGBA8 extent | Upload µs, scalar → NEON | Writeback µs, scalar → NEON |
|---|---:|---:|
| 400×240 | 96.49 → 11.98 | 79.89 → 10.38 |
| 800×480 | 319.14 → 38.96 | 318.70 → 40.92 |
| 1200×720 | 725.94 → 89.60 | 756.32 → 100.10 |

These are M1 CPU medians over 20 interleaved batches per implementation, each averaging 32 repeated conversions of the same buffers after warmup. The test compared full buffers after both paths ran. It excludes GL driver uploads and GPU work. Game frequency, A15 throughput and battery impact require separate measurements.

A separate A15 instrumentation run using a fresh Luigi route found 340 complete RGBA8 tiles (87,040 bytes) across four ranges on only two of 960 refreshes. Refresh 531 accounted for 336 tiles and refresh 626 for four. There were no RGBA8 writebacks. All eight guest-work windows matched the reference. Temperature stayed nominal while charging. This low coverage limits the opportunity on this route, so the NEON experiment remains private.

### Private vertex processing tests

A value-only bounds reduction passed 24,579 comparisons against the original iterator-based implementation plus an empty-input rejection. A15 emitted unsigned vector min and max. A separate indexed triangle-list path widens complete triples on cache misses, retaining the full source range for cache validation. It passed 19,932 sanitizer cases against the original primitive assembler, including 4,896 indexed lists. A15 emitted vector widening for both byte and halfword indices. Both changes compiled together for A15. Their effect when index caching is active requires game testing.

### SE3 ordered upload reuse and prepared index cache

One 960-refresh Luigi pair ran control first with separate fresh save directories and 64 MiB upload banks. The phone was charging and remained nominal in both runs. The candidate enabled ordered upload reuse and prepared index caching together. Both completed all 960 refreshes. All eight guest-work windows and both LCD hashes at 600 and 960 matched. The lower LCD at 600 was uniform. Both were populated at 960.

| Metric | Control | Both enabled |
|---|---:|---:|
| Refreshes per second | 51.03 | 57.21 |
| Mean wall ms | 19.593 | 17.478 |
| Emulation thread ms | 13.309 | 11.130 |
| Wall p99 ms | 26.075 | 25.472 |
| Worst ms at refresh 531 | 59.488 | 57.354 |
| Refreshes over 25 ms | 20 | 10 |
| Uploaded MB, decimal | 3,549.36 | 140.61 |
| Upload ms per refresh | 1.145 | 0.093 |
| End footprint MiB | 530.66 | 555.36 |
| Audio underrun callbacks | 209 / 1,206 | 66 / 1,077 |

The cache hit 424,800 of 426,415 lookups. Avoiding repeated work can leave very little for a faster cache-miss handler on this route. The comparison cannot separate the two changes or rule out warmup effects. Repeat with reversed order, other scenes and longer thermal observation before enabling on smaller devices. No battery result is available.

### SE3 reverse order and isolated caches

Repeating with both caches first and the control second produced 57.46 versus 50.93 refreshes/s. At refresh 531 the candidate took 60.60 ms versus 56.44 ms, so the opening hitch remains. Two additional runs enabled one cache at a time. The table averages the two orders where available.

| Configuration | Runs | Refreshes/s | Emulation thread ms | End MiB |
|---|---:|---:|---:|---:|
| Neither | 2 | 50.98 | 13.294 | 530.76 |
| Prepared indices | 1 | 55.76 | 11.527 | 532.25 |
| Ordered upload reuse | 1 | 51.97 | 12.917 | 553.49 |
| Both | 2 | 57.33 | 11.065 | 554.87 |

All six 960-refresh runs matched all eight guest-work windows and both LCD captures. The phone stayed nominal while charging. Speaker volume was zero, so callback counts cannot establish audible quality. Prepared indices alone accounted for most of the observed benefit on this route. The end footprint difference of 1.49 MiB is scene-specific. Long runs, other games and pressure testing remain open before changing phone defaults.

### Combined vertex bounds and triangle-list replay

With caching enabled, a private M1 pair per game compared the same replay harness and shared objects with only the rasterizer rebuilt. Kirby ran control first and Link ran candidate first. Both matched the reference ledger and original dual-screen checkpoints at 100% guest timing with zero skipped draws.

| Game | Process CPU ms | Emulation thread ms | Wall p99 ms |
|---|---:|---:|---:|
| Kirby | 6.697 → 6.522 | 6.271 → 6.105 | 18.501 → 18.422 |
| Link | 6.495 → 6.341 | 6.079 → 5.932 | 18.001 → 18.307 |

Link p99 rose while average CPU fell. These samples do not establish sustained gains or isolate either change. Both experiments remain private.

### Longer SE3 prepared-index check and memory pressure

A fresh 1,800-refresh Luigi comparison ran prepared indices first, then the control after cooldown. Both used the same 64 MiB upload banks and uploaded 10,439,378,944 bytes. The prepared cache hit 792,291 of 797,344 lookups. All 15 guest-work windows and both full LCD captures at 960 and 1800 matched. The lower screen was uniform at 1800.

| Measurement | Control | Prepared indices |
|---|---:|---:|
| Refreshes/s | 51.60 | 56.00 |
| Emulation thread ms | 15.095 | 12.505 |
| Vertex preparation ms | 2.697 | 0.374 |
| Wall p99 ms | 25.608 | 22.161 |
| Refreshes over 25 ms | 31 | 10 |
| Worst ms at 531 | 76.637 | 64.718 |
| End footprint MiB | 555.46 | 559.78 |
| Audio underrun callbacks | 360 / 2,233 | 163 / 2,059 |

The phone was charging. The control reached fair thermal state at the final two samples. The candidate stayed nominal. During refreshes 601–1200, both nominal, mean wall time fell from 23.474 to 19.708 ms. This is one short comparison on one title. Full speed, other games and battery savings remain unproven. The SE3 default is unchanged.

Separately, 746cde57 releases CPU vertex snapshots and prepared indices on iOS memory warnings at an active or paused renderer boundary. It preserves GL storage and outstanding immutable leases and disables reuse until the renderer is recreated. A cross-thread test sent 10,000 warnings. Sanitizers and 32,343 upload-order checks passed. Device memory relief has not been measured.

### SE3 automatic tuning and thermal limits

Automatic game tuning now selects prepared indices for the measured Luigi title and SE3 OS build at 1× with fixed 100% timing and no skipping. The selection belongs to the new renderer instance. Explicit index settings and manual tuning take precedence. The automatic decision passed host eligibility checks and an iOS link. The phone measurements enabled the same cache by diagnostic override. The automatic menu path still needs physical confirmation.

In a separate 1,800-refresh test with both caches, the SE3 reached 57.12 refreshes/s, 11.694 ms emulation-thread CPU, 20.912 ms wall p99 and 585.61 MiB terminal footprint. All 15 windows and both LCD checkpoints matched. Underruns remained at 122 of 2,018 callbacks. Thermal state went from nominal to fair.

The longer combined trial stopped at serious thermal state at refresh 2880. The first 24 windows and both LCDs at 2399 matched the historical control. In the heavy section at 2401–2760, mean wall time was 22.328 ms versus 30.677 ms historically, with 21.154 ms on the emulation thread and 3.481 ms in draw submission. Different driver warmth, thermal state and instrumentation limit the comparison. No final audio result or 3000 capture was available. Upload reuse stays experimental on SE3.

### Diagnosing refresh overhead

A separate SE3 run of 1,800 refreshes with both caches and full timing turned off reached 57.76 refreshes/s. All 1,800 presentations were submitted without coalescing. The final dual-screen bytes, 797,344 hardware draws and 540,483,555 vertices matched the instrumented run. Underruns affected 98 of 1,996 callbacks. The phone was charging, starting nominal and measuring fair at the postflight check. This run also omitted the midpoint capture, live thermal samples and detailed guest ledger. The 0.64 refresh/s difference cannot be attributed solely to timing overhead.

For future iOS benchmark launches, set CARA_REFRESH_ONLY=1 with CARA_BENCHMARK_FRAMES and omit CARA_REFRESH_TIMING and CARA_FRAME_TIMING. The latter flags take precedence when present. This mode retains the refresh CSV, requested parity captures and runtime thermal reports without full draw phase timing. Check consecutive rows from 1 through the target count. CSV intervals measure run loop completions. Synchronous capture can increase the next interval. Use full timing separately to check guest work. The lightweight mode passed 24 flag combinations and iOS syntax checks. Its physical overhead remains unmeasured.

A private CaraInterp candidate forwarded an unshifted ADD result into a second ADD. The M1 Luigi comparison matched all 3,002 guest rows and five dual-screen checkpoints. Mean emulation-thread CPU rose from 18.545 to 18.810 ms and refreshes over 30 ms rose from 71 to 135. The candidate remains disabled despite shorter ARM64 code.

### Physical refresh-only check

The SE3 diagnostic built from 9770c073 with private save isolation and power sampling completed 1,800 consecutive Luigi refreshes. The build reused unchanged libraries and older generated revision metadata. Both caches were enabled by diagnostic override. At fixed 100% clock and speed it submitted all 1,800 presentations without coalescing and averaged 57.80 refreshes/s. The final frame and refresh 960 matched the previous full-timing run byte for byte on both LCDs. The totals matched at 797,344 hardware draws and 540,483,555 vertices. Refresh-only mode cannot compare guest ticks. The phone was charging, nominal through 1740 and fair at the end. Audio reported 97 underruns in 1,995 callbacks with the speaker volume at zero.

The slowest rolling 120-refresh interval was 1015–1134, averaging 18.97 ms. Reaching 59.834 refreshes/s in that interval requires about 2.26 ms less per refresh. Refresh 531 still took 70.76 ms and p99 was 21.83 ms. The previous combined run with full instrumentation averaged 19.59 ms in its slowest 120-refresh interval. Different binaries and driver warmth prevent assigning this difference to instrumentation alone.

Run `python3 tools/compare_ios_refresh.py BEFORE AFTER --width 120` on private replay directories containing PLAN.json and data/. The comparison checks a fixed-speed launch, uninterrupted submissions, consecutive refresh intervals, aggregate draw counts, active audio and exact intermediate and final stacked captures. It compares the guest ledger when both runs have full timing. A zero guest-window count means guest timing parity remains unverified. Check hardware, game content, cache state, build provenance and thermal conditions separately.

### Four-lane VFP on M1

One cold Luigi comparison ran CARA_FASTINTERP_VFP_SIMD=3 first and mode 0 second in the same M1 executable. At refreshes 301–3000, mode 0 versus 3 used 18.647 versus 18.714 ms of emulation-thread CPU per refresh. Wall p99 rose from 30.834 to 32.471 ms, and refreshes over 30 ms increased from 61 to 80. In the hardware-counter interval 2401–2800, retired instructions fell from 185.130 to 184.343 million per refresh but cycles rose from 67.208 to 68.288 million. All 3,002 guest rows and five dual-screen checkpoints matched at fixed 100% timing with no skipped draws. The experiment stays off by default.

### SE3 decoded block capacity

A private SE3 diagnostic using 9770c073, 1× GLES and both vertex caches compared 32,768 decoded blocks per core with the default 16,384. Both refresh-only runs stayed nominal while charging. The larger cache ran first, followed by the fresh control after cooldown. Both submitted all 1,800 presentations and matched the full dual-screen images at 960 and 1800.

| Metric | 16,384 | 32,768 |
|---|---:|---:|
| Refreshes/s | 58.01 | 59.43 |
| Refreshes 1015–1134 mean ms | 18.707 | 17.266 |
| Slowest rolling 120-refresh mean ms | 18.722 | 17.559 |
| Wall p99 ms | 20.108 | 21.388 |
| Peak ms at 531 | 54.30 | 75.69 |
| Audio underrun callbacks | 87 / 1,986 | 31 / 1,940 |
| End footprint MiB | 584.86 | 626.02 |

With full counters, the larger cache reached 58.76 refreshes/s and averaged 10.99 ms of emulation-thread CPU. It matched all 15 guest-work windows and both screen captures against the prior instrumented control. Thermal state reached fair at the final sample. The larger cache remains experimental pending tests with prepared indices alone, longer routes and repeat measurements of the opening hitch. To compare explicit overrides, the iOS comparison tool reports CARA_FASTINTERP_CACHE_ENTRIES. A missing override means the frontend selects the capacity.

A separate M1 Luigi test compared scalar and NEON tag lookup with the same 32,768-entry cache. The only manifest difference was the lookup switch on all four cores. All 3,002 guest rows and five full screen captures matched. In refreshes 301–3000, emulation-thread CPU rose from 18.741 to 19.512 ms and wall p99 rose from 31.982 to 40.476 ms. This single pair provides no reason to enable NEON tag lookup.

### Isolating decoded capacity on the SE3

With only the prepared index cache active, doubling decoded capacity improved the 1,800-refresh Luigi replay from 56.59 to 58.29 submitted refreshes/s. These are single observations on power at nominal thermal state, with zero volume and the audio callback running. Both full dual-screen captures at 960 and 1800 matched. All three runs submitted 797,344 draws and 540,483,555 vertices.

| Measurement | 16K indices | 32K indices | 32K indices and ordered vertex reuse |
|---|---:|---:|---:|
| Mean ms over 1015–1134 | 19.992 | 18.407 | 17.266 |
| Overall p99 ms | 21.899 | 19.638 | 21.388 |
| Refresh 531 ms | 53.99 | 67.74 | 75.69 |
| Audio underrun callbacks | 142 / 2,037 | 77 / 1,978 | 31 / 1,940 |
| End footprint MiB | 558.38 | 601.53 | 626.02 |

The 32K index-only configuration had the lowest overall p99. Adding ordered reuse gave the highest throughput but worsened the opening hitch further. No configuration established sustained native speed.

A separate M1 allocation probe reserved four decoded caches, switched to eight ways, cleared and invalidated them, then filled one core. Deferring writes to untouched block storage reduced the footprint delta at 32K from 85.81 to 22.89 MiB with one core full. At 16K it went from 43.59 to 12.19 MiB. Three samples per setting agreed to two decimals. This measures cache storage in isolation. First use can move page faults into gameplay. The prototype passed 400,000 capacity operations and two 1.6-million-operation differential suites under AddressSanitizer and UndefinedBehaviorSanitizer. Device hitch and memory measurements are still needed.

### Dependent word loads on M1

A single control-first Luigi replay of a static two-load handler reduced mean emulation-thread CPU over refreshes 301–3000 from 19.246 to 18.813 ms. Wall p99 moved from 34.177 to 33.867 ms. All 3,002 ledger rows and five dual-screen captures matched. The control was slower than earlier runs, and retired instructions rose slightly in the 2401–2800 window. Keep this experimental pending reverse-order checks.

In reverse order the candidate took 18.636 ms of emulation-thread CPU versus 18.552 for control. Wall p99 was 31.704 versus 30.610 ms and the count above 30 ms was 80 versus 51. The candidate retired more instructions in both orders over refreshes 2401–2800. All 3,002 rows and five screen pairs matched again. The first speedup did not repeat, so the two-load handler stays out of the default interpreter.

### SE3 first-touch costs

On the same 32K Luigi replay with prepared indices and no ordered upload reuse, three builds changed when decoded block storage first received writes. Unused cores still reserved the same address range. Each run submitted 1,800 refreshes, with exact full dual-screen RGBA at 960 and 1800, 797,344 draws and 540,483,555 vertices. All thermal samples were nominal while charging. Each column represents one run.

| Measurement | All cores prepared | Deferred until use | Core 0 prepared |
|---|---:|---:|---:|
| End footprint MiB | 601.53 | 537.77 | 539.27 |
| Refreshes/s | 58.29 | 58.15 | 57.90 |
| Overall p99 ms | 19.64 | 21.04 | 21.50 |
| Refresh 531 ms | 67.74 | 74.65 | 68.47 |
| Mean ms over 1015–1134 | 18.407 | 18.486 | 18.834 |
| Audio underrun callbacks | 77 / 1,978 | 84 / 1,982 | 91 / 1,990 |

Both deferred write strategies reduced physical footprint, but neither improved throughput or p99. Preparing core 0 brought the opening hitch close to baseline. The slower tail even with core 0 prepared makes it difficult to attribute the difference to page faults. Keep both variants experimental.

With ordered vertex reuse enabled, preparing only core 0 reduced end footprint from 626.02 to 564.08 MiB, p99 from 21.39 to 20.07 ms and the opening hitch from 75.69 to 70.93 ms. Throughput fell from 59.43 to 59.18 refreshes/s. The heavy interval averaged 17.637 versus 17.266 ms and audio underruns increased from 31 to 42. Both captures and GPU work totals matched. These single runs do not establish a sustained speed gain.

### A32 NOP on M1

A private decode pass mapped only unconditional 0xe320f000 to the existing NOP handler after tick and flag analysis. It retained the original single-step decoder. The test suite covered 4,120 differential cases. The hot block containing this instruction accounted for 10,712,474 weighted entries. All 3,002 guest rows and five dual-screen pairs matched in a candidate-first Luigi replay. Over refreshes 301–3000, emulation-thread CPU barely changed at 18.650 versus 18.643 ms and wall p99 increased from 31.668 to 32.246 ms. Retired instructions fell from 184.966 to 184.456 million per refresh over 2401–2800. The isolated shortcut remains experimental.

### SE3 hitch diagnosis with full counters

A private 1,800-refresh Luigi replay on A15 sampled wall, emulation-thread and process CPU time per refresh, along with nested renderer timings. The 32K configuration used prepared indices and ordered upload reuse at 100% guest clock and speed. All 15 guest-work windows and complete stacked images at 960 and 1800 matched the prior full-counter run, with no skipped or coalesced submissions. All 30 thermal samples were nominal. The added counters can affect timing. The scopes overlap, so their times must not be added.

| Measurement | Refresh 531 | Refresh 538 | Mean over 1015–1134 |
|---|---:|---:|---:|
| Wall ms | 78.863 | 39.440 | 18.218 |
| Emulation-thread CPU ms | 53.457 | 28.490 | 16.860 |
| Process CPU ms | 59.932 | 30.285 | 18.504 |
| Shader compile/link calls | 61 | 32 | 0 |
| Shader compilation ms | 29.514 | 17.136 | 0 |
| Draw ms | 57.608 | 28.749 | 6.301 |
| Draw submission ms | 9.899 | 6.113 | 3.007 |
| Presentation ms | 1.414 | 0.259 | 0.247 |

All 120 refreshes in the sustained interval exceeded the 16.713 ms native budget. GPU draws averaged 813 per refresh. The 1.505 ms mean excess persisted without any shader compilation. The guest execution timer includes graphics work. Neither it nor the emulation-thread timer isolates interpreter time.

The iOS comparison tool now checks both replays at each run's peak and slowest rolling interval. It reports the probe and pipeline settings separately. Verify archive presence and contents independently because identical settings can describe both a first launch and a warm launch.

### Warm shader archive on the same SE3 diagnostic

The first run saved 65 source pairs and no driver binaries. The next run started with only that verified archive in a fresh directory. Both used paced predictive GLES preparation. The warm run linked 42 programs speculatively and reported no late speculative links. All 15 guest-work windows and both stacked RGBA checkpoints matched. Both runs began nominal and ended at fair thermal state.

| Measurement | Learning | Warm |
|---|---:|---:|
| Compile/link calls through refresh 530 | 9 | 94 |
| Compile/link calls at 531–538 | 95 | 10 |
| Compile/link calls over 1–1800 | 137 | 137 |
| Refresh 531 ms | 63.526 | 42.739 |
| Refresh 538 ms | 36.228 | 22.052 |
| Mean ms over 1015–1134 | 18.268 | 18.309 |
| Overall p99 ms | 19.991 | 20.357 |
| Submitted refreshes/s | 58.542 | 58.555 |
| Audio underrun callbacks | 65 / 1,969 | 66 / 1,969 |

The work moved earlier. The observed peak improved, but p99 and the later sustained interval did not. These trials used experimental vertex reuse and 32K capacity. Do not extrapolate to the default profile or infer battery savings.

A second private build tried up to two programs per pacing interval, checking the same deadline and 2 ms reserve before each attempt. It used the same archive. All 65 programs linked ahead of demand, with no recorded late speculative links. Refresh 1267 fell from 27.404 to 16.996 ms. Refresh 531 rose from 42.739 to 48.971 ms despite zero compile calls in both runs. Overall p99 rose from 20.357 to 22.760 ms and audio underruns rose from 66 to 73. Both captures and all 15 guest windows matched. The second attempt stays disabled.

### M1 terminal compare, NOP and equal branch

A static AArch64 handler for the exact terminal A32 compare against zero, unconditional NOP and BEQ sequence ran 12,553,996 times in a separate count replay. One block accounted for 10,712,474 of those executions. All 3,002 guest ledger rows and both screens at five checkpoints matched in the performance pair and the count replay. Over refreshes 2401–2800 the handler retired 184.404 million instructions per refresh versus 185.153 million in the control, but took 72.475 million cycles versus 69.981 million. Emulation-thread CPU over 301–3000 rose from 19.198 to 20.947 ms. Reversing the order reproduced the slowdown. Emulation-thread CPU went from 18.986 to 19.322 ms and wall p99 went from 34.842 to 35.310 ms. Heavy-scene instructions fell 0.48% while cycles rose 4.21%. Both orders matched all guest rows and captures. The handler remains out of main.

### SE3 emulation-thread CPU attribution

In a private full-counter Luigi run at 32K with both vertex caches and no shader archive, nested CPU timers charged each interval to its innermost category. Guest execution includes the interpreter, decoding and memory access. GPU commands measure CPU work on the issuing thread. The owner also runs code outside the timed scopes. These measurements include profiling overhead. All 1,800 intervals matched the reference guest and GPU counts. Both complete LCD checkpoints and all 15 guest windows matched. The SE3 was nominal through refresh 1680 and fair at the last two samples.

| CPU ms per refresh | 132 | 531 | Mean 1015–1134 |
|---|---:|---:|---:|
| Emulation thread | 33.502 | 49.634 | 17.271 |
| Guest execution including memory | 31.746 | 8.367 | 9.228 |
| Graphics commands | 0.161 | 40.439 | 7.195 |
| System calls | 0.949 | 0.569 | 0.559 |
| DSP tick | 0.036 | 0.012 | 0.023 |
| Other timed work | 0.418 | 0.181 | 0.190 |

With category and hitch probes active, the iOS replay comparator verifies all per-refresh category times and entry counts against each window, rejects clock errors and counter overflows, and reports CPU attribution at each run's peak and slowest interval. The mean above uses the fixed scene 1015–1134 for consistency with earlier runs.

On M1, refresh 132 had 3,201,100 dispatches and 645,565 block exits. The neighboring refreshes had 191,119 and 616,152 dispatches. All 27,283 exclusive stores at 132 succeeded in mapped RAM. The synchronization workload was frequent but showed no failed store retries. The optional secondary link found 65,053 of the 97,691 successors missed by the primary link, leaving 32,638 full lookups. These are diagnostic counts.

In two 3,000-refresh Luigi comparisons on M1, the secondary link reduced emulation-thread CPU over refreshes 301–3000 from 18.994 to 18.582 ms with control first and from 19.315 to 18.595 ms in reverse order. Wall p99 improved from 35.355 to 34.357 ms and from 36.836 to 34.355 ms. Both orders matched the guest ledger and LCD samples. Shorter windows were mixed. Startup p99 rose 10.93% in the first pair and p99 over 601–1200 rose 3.24% in the second. Keep the option experimental pending cross-title and SE3 testing.

A separate SE3 pair with CPU category timing off enabled only index payload identity reuse over the same experimental caches. It avoided 1,199,182,592 bytes of comparisons over 757,879 identity hits. Mean reuse checks fell from 0.400 to 0.339 ms, but submitted refreshes/s stayed near 58.51 and p99 rose from 19.791 to 20.541 ms. Both runs reached fair at 1740. All 1,800 guest and GPU count rows and both checkpoints matched. No default change.

### Secondary block links on M1 Macs

The native Mac OpenGL frontend now enables the existing validated secondary successor slot on the M1 CPU family. Explicit settings win, including CARA_FASTINTERP_SECONDARY_LINK=0 for a control. The Metal and iOS defaults are unchanged. This option checks the current slot tag and preserves replacement accounting, mode checks and invalidation. A failed match takes the ordinary lookup path.

| M1 replay | Emulation-thread CPU ms, off → on | Process CPU ms, off → on | Wall p99 ms, off → on |
|---|---:|---:|---:|
| Luigi, control first | 18.994 → 18.582 | 20.170 → 19.724 | 35.355 → 34.357 |
| Luigi, candidate first | 19.315 → 18.595 | 20.545 → 19.742 | 36.836 → 34.355 |
| Kirby, control first | 5.929 → 5.826 | 6.354 → 6.248 | 17.664 → 17.510 |
| Link, candidate first | 5.878 → 5.738 | 6.322 → 6.193 | 17.181 → 17.263 |

These are same-binary trials on one M1, after 300 warmup refreshes. Kirby ran through 1650 and Link and Luigi through 3000. Guest rows and both LCDs matched at every sampled checkpoint with 100% guest clock and no skipping. Link wall p99 increased by 0.082 ms. Kirby process CPU p99 increased from 13.128 to 13.246 ms. The short default-policy replay separately checked that all four cores honored both automatic selection and explicit disable.

On SE3 the same Luigi option reached 58.45 refreshes/s between two controls at 58.51 and 58.42. Its wall p99 was 21.51 ms versus 19.79 and 20.48 ms. Mean emulation-thread CPU over 1015–1134 fell to 16.979 ms versus 17.043 and 17.087 ms. The 1,800 guest and graphics count rows and both checkpoints matched. All three runs reached fair at refresh 1740. The small scene-specific saving did not justify enabling this option on SE3.

### SE3 background first-draw preparation

The private diagnostic learned 65 GPU program pairs and 65 first-draw configurations. The next two fresh launches received byte-identical copies of just the shader archive and its draw hints. Both enabled predictive GLES linking. The worker ran first and prepared all 65 programs on a shared context by 1.20 s. The control linked 65 during pacing slack by 1.51 s. All 15 guest windows and both complete stacked images matched, with no skipped submissions. This was one pair on a warm driver.

| Per-refresh measurement | Paced linking | Shared-context preparation |
|---|---:|---:|
| Emulation-thread CPU ms | 11.065 | 11.046 |
| Process CPU ms | 12.201 | 12.218 |
| Wall p99 ms | 21.029 | 20.758 |
| Refresh 531 ms | 43.131 | 45.764 |
| Refresh 538 ms | 18.686 | 20.643 |
| Submitted refreshes/s | 58.649 | 58.664 |

The worker reduced draw submission at 531 from 7.032 to 4.396 ms, but the renderer still issued 35 shader compile calls there. Across the route, 72 compile or link calls remained on the emulation thread compared with 137 in the control. These counts exclude background work. Process CPU did not improve. The comparison tool checks pre-launch copies in check/cache when the first-draw setting differs.

In a separate M1 Luigi trial with secondary linking enabled on both sides, jumping directly to the block terminator after a failed fused ARM comparison preserved all 3,002 guest rows and ten LCD images. It increased process CPU from 19.570 to 19.899 ms and wall p99 from 30.793 to 33.500 ms over refreshes 301–3000. The shortcut stays private.

A private follow-up deferred fragment compilation only when the live vertex and fragment sources exactly matched a completed worker program. The emulation thread made 22 compile or link calls instead of 72. However, refresh 531 took 48.874 ms, process CPU averaged 12.288 ms and the run ended at fair thermal state. All 15 guest windows and both captures matched the seeded control. Neither background variant qualified for a default change.

### SE3 NEON vertex comparison

For alternate upload candidates, a private NEON path checked the first and last 16 bytes together and compared only the uncovered interior. Short buffers retained the scalar check. Tests included 619,472 differential comparisons, 262,148 protected-page cases and 32,343 upload-search cases. A15 assembly contained vector XOR, OR and unsigned horizontal maximum instructions.

The replay matched 22 fields on every refresh, 15 windows, both stacked captures and all 13 available search checkpoints. Mean reuse checks moved from 0.401 to 0.397 ms over the route and from 0.592 to 0.584 ms over 1015–1134. Overall p99 fell from 20.475 to 19.804 ms while the worst interval rose from 60.009 to 80.106 ms. The control reached fair and the candidate stayed nominal. The small local difference and inconsistent tails do not support a default change.

### Fractional LCD borders and guest timing controls

The iOS GLES presenter now clamps the shared LCD edge and lower screen padding
during fractional linear enlargement, including intersections with the stereo
seam. This affects the final drawable, including GLES fallback from Motion.
The source atlas, texture samplers and guest execution are unchanged. Fit and
integral nearest blits need no extra work. Fractional output can require extra
narrow blits. Device cost and physical iPad parity remain unmeasured.

On M1 OpenGL, disabling repairs failed the 3× upper 1501×901 case at the
first pixel. With repairs, tests/cara_lcd_edges.cpp passed 180 synthetic cases
(122,174,020 pixels) against a per-LCD bilinear reference within one channel
level, including 3× to 4× nearest staging. No interior or outside-viewport
changes were allowed. The prior stereo suite also passed 829,136 pixels.

A separate M1 Luigi experiment changed fused ARM branch costs and Thumb
decode costs together. The control reproduced 968/968 historical guest rows.
The candidate diverged at refresh 1 and matched only 4/961 rows through
refresh 960. At 22 checkpoints through that refresh, 10 upper images and
3 lower images differed even though both matched at 950 and 960. Keep the
existing execution costs. This comparison measures compatibility, not which
timing model best represents hardware. No speedup is inferred.

### M1 branch and scheduler checks

A private shortcut sent failed ordinary A32 B predicates directly to the block
terminator after charging the original ticks. Luigi matched all 3,002 guest
rows and ten LCD images. Over refreshes 301–3000 process CPU rose from
19.539 to 19.721 ms and wall p99 from 30.790 to 33.694 ms. The improvement
at refresh 132 did not carry through the route. No execution change shipped.

A separate synthetic test checked timer progress when a compatibility setting
divides the charge for each block by a power of two. With a shift of four,
repeated five-tick blocks could leave a one-unit slice unconsumed after 64
blocks on the existing decoder. The experimental timing migration extended
this risk to more loops. For a 12-MOV prefix followed by SUBS and BNE,
the existing cost consumed the slice in one iteration. The candidate ran
all 37 iterations before reaching an exit pad.

A private prototype carried the fractional charge into the next flush.
It passed 256 bounded and finite-loop cases across both decoders, shifts
0, 1, 2 and 4, eight prefix lengths and both secondary-link modes. Testing
used 100% guest clock and cleared the remainder before each case. This
checks progress only. It does not establish event timing across restored
states, shift changes or compatibility with affected games. The Luigi
comparison used zero shifts. No game freeze was observed.

### SE3 input texture bindings and unused lookup tables

Three paced 1,800-refresh Luigi trials used the same A15 diagnostic binary,
32K block capacity, prepared indices and ordered vertex reuse. Each used a
fresh directory, no shader archive and a nominal thermal start after cooldown.
All thermal samples stayed nominal. The comparison tool now requires full
per-refresh bookkeeping for changes to either switch. Both trials matched
the control on 1,800 guest and graphics rows, 15 timing windows and complete
stacked RGBA at 960 and 1800. Each refresh had exactly one submission.

| Measurement | Control | Retain input bindings | Defer unused tables |
|---|---:|---:|---:|
| Emulation-thread CPU ms | 10.954 | 11.026 | 11.052 |
| Process CPU ms | 12.087 | 12.168 | 12.191 |
| Wall p99 ms | 21.913 | 20.847 | 19.461 |
| Submitted refreshes/s | 58.739 | 58.661 | 58.681 |
| Mean ms at 1015–1134 | 17.941 | 18.075 | 18.199 |
| Audio underrun callbacks | 63 | 61 | 61 |

These single runs were performed in table order. Shader compilation time
at 531 fell from 29.984 to 21.145 to 11.151 ms, so differences in driver
warmth may affect the results. Neither change reduced measured CPU time
or the sustained interval. Both remain disabled by default.

### SE3 driver threading and buffer flushes

Two more private trials used the preceding control and the same fixed
settings, with a cooldown and a nominal thermal probe before each run.
All 1,800 refresh rows, 15 guest windows and both RGBA captures matched
in each comparison. Each refresh submitted once and thermal samples
stayed nominal. Single runs with a shared earlier control cannot separate
small differences from drift or driver warmup.

| Measurement | Control | Threaded EAGL | Implicit flush |
|---|---:|---:|---:|
| Emulation-thread CPU ms | 10.954 | 10.977 | 11.047 |
| Process CPU ms | 12.087 | 12.219 | 12.190 |
| Wall p99 ms | 21.913 | 26.774 | 19.651 |
| Submitted refreshes/s | 58.739 | 58.824 | 58.710 |
| Mean ms at 1015–1134 | 17.941 | 17.970 | 18.114 |
| Audio underrun callbacks | 63 | 58 | 62 |

With driver threading, draw submission fell from 1.617 to 0.013 ms
and presentation from 3.589 to 0.100 ms per refresh. Stream mapping
rose from 0.016 to 3.418 ms. These are elapsed scopes that can include
waiting and overlap other scopes. Intervals above 25 ms increased from
9 to 23. Neither change qualified for a default.

The isolated timer carry prototype also passed 1,536 ARM and Thumb
event checks and 280 timer-only restores. Direct tests covered 20,480
event deliveries across eight clock settings. The 100% tests matched the
integer calculation. At 75%, 133% and 150%, rounding could leave a one-tick
difference even without a shift. No queued-event restore or whole-game
compatibility claim follows from these synthetic tests.

### M1 decoded block lookup prediction

An allocation-time way hint selected a candidate in each eight-way set.
Every access still checked the full PC tag and used the normal search on
a miss. In a separate instrumented pass through refresh 966, 14,276,786
of 20,512,142 probes hit the predicted way. Primary and secondary link
hits bypassed this count. The uninstrumented Luigi replay matched 3,002
guest rows and ten LCD images. Over 301–3000, process CPU rose from
19.317 to 20.124 ms and wall p99 from 31.706 to 33.978 ms. The hint
stays private.

### Separating CPU consumption from renderer waits

For paired graphics switches with host CPU timing, the comparison tool
reports emulation-thread and process CPU separately from elapsed renderer
scopes. Rechecking four SE3 comparisons matched all 1,800 rows and both
captures in each. On threaded GLES, refresh 145 spent 13.080 ms mapping
buffers while the owner consumed 4.214 ms of CPU across the entire refresh.
Time spent waiting can occupy the emulation thread without consuming CPU.

A separate private build tried staging uniforms in CPU memory and sending
the used range with glBufferSubData under threaded GLES. The control
completed 1,800 refreshes at 58.754 submissions/s with both captures and
15 windows matching the earlier threaded run. The candidate passed the
standalone byte and ring-wrap checks. Its live display rate fell to 2.34
at the refresh 600 report while nominal. The test was terminated early.
No complete parity or timing result exists for that candidate.

On M1 a private fixed-mask return path for POP with r4 and PC, or r4–r6
and PC, matched all 3,002 Luigi guest rows and ten LCD samples. Process
CPU increased from 19.520 to 19.817 ms over refreshes 301–3000 and by
3.46% over 2401–2800. Neither runtime experiment shipped.

The timer carry prototype also matched scheduler traces across 24 restores
with queued events, 11,520 slices and 864 callbacks. At 100% guest clock
4,096 shift transitions matched the integer reference. A clock percentage
change still resets any fractional remainder. These scheduler fixtures
do not cover an entire game restore.

### SE3 Luigi automatic 32K decoded cache

Automatic game tuning now requests 32,768 decoded blocks per core alongside
prepared indices on the existing Luigi profile (iPhone14,6, OS build 24B156,
1×, fixed 100% guest clock and speed, no frame skipping or display effects).
The request is local to the game worker. Explicit capacity overrides win.
A memory warning prevents the automatic increase for replacement cores in
that session. Live cache addresses and allocations remain stable. Other
profiles retain their prior defaults.

Each pair below used a single diagnostic binary, native GLES, no ordered
vertex upload reuse and 3,000 paced refreshes. The explicit comparison
ran 16K first. The independent automatic comparison ran 32K first and
used a test-only benchmark allowance to exercise the normal title selector.
All four cores reported the intended capacities in both automatic runs.
The allowance and receipts are absent from the normal app. All four
runs started nominal, ended fair and recorded 1,515,697 prepared-index hits.
Each comparison matched 3,000 guest and graphics rows, 25 timing windows
and full stacked RGBA at 960 and 3000. Every refresh submitted once.

| Metric | Explicit 16K | Explicit 32K | Override 16K | Automatic 32K |
|---|---:|---:|---:|---:|
| Emulation-thread CPU ms | 15.652 | 15.034 | 15.719 | 14.929 |
| Process CPU ms | 16.818 | 16.207 | 16.895 | 16.096 |
| Submitted refreshes/s | 50.41 | 51.70 | 50.23 | 51.92 |
| Wall p99 ms | 26.856 | 26.165 | 27.028 | 25.901 |
| Peak ms | 72.232 | 53.351 | 72.573 | 77.090 |
| Audio underrun callbacks | 691/3808 | 591/3713 | 710/3822 | 567/3698 |
| End footprint MiB | 625.85 | 668.25 | 626.41 | 668.00 |

The larger cache reduced emulation-thread CPU by 3.9% and 5.0%. The
automatic run used 41.6 MiB more memory and its worst interval increased
by 4.5 ms. Neither pair achieved sustained native speed. Host sanitizers
covered worker isolation, pressure, reconstruction, explicit overrides and
400,000 independent cache operations. The normal ARM64 iOS target linked.

### Private SIMD and compiler trials

An A15 NEON lighting and fog conversion used vector division and preserved
resident signed zeros on equal pairs. Optimized and sanitized tests each
matched 71,717,888 entries. On the 32K route the inclusive LUT scope fell
from 0.0847 to 0.0732 ms. Process CPU was essentially flat at 16.207 and
16.204 ms and peak time rose from 53.35 to 77.22 ms. All 3,000 rows,
25 windows and both stacked images matched. Keep the scalar default.

On M1, executor-only IR profiling trained on Luigi and Kirby reduced Link
process CPU by 1.7% in one pair, but p99 rose from 17.356 to 18.209 ms,
with a 239 ms outlier. The executor body grew 24.7%. Separately, omitting
redundant Thumb arithmetic flags immediately before fused comparisons
increased Luigi emulation-thread CPU by 4.1%. Both experiments preserved
3,002 guest rows and five dual-screen checkpoints each. Neither shipped.

### SE3 automatic 32K cache footprint

The measured SE3 Luigi profile keeps all 32,768 slots per core. Core 0
prepares its block headers immediately. On cores 1–3, invalid tags keep
unused storage unreachable. The first allocation initializes its header
and makes future clears invalidate every header on that core. Block
addresses stay stable. Explicit capacity overrides retain eager preparation.

In one paired 3,000-refresh SE3 diagnostic, automatic selection ran first.
An explicit 32K override in the same binary provided the eager control.
All four cores reported 32K on both launches. Both began nominal and
ended fair. Each refresh submitted once at fixed 100% guest clock and
speed settings. All 3,000 guest and graphics rows, 25 timing windows and
complete stacked images at 960 and 3000 matched.

| Metric | Eager | Deferred secondary cores |
|---|---:|---:|
| End physical footprint MiB | 668.52 | 605.58 |
| Emulation-thread CPU ms | 15.039 | 14.934 |
| Process CPU ms | 16.209 | 16.095 |
| Submitted refreshes/s | 51.65 | 51.89 |
| Wall p99 ms | 26.123 | 25.928 |
| Peak ms | 73.343 | 75.420 |
| Audio underrun callbacks | 587/3718 | 571/3699 |

The measured saving was 62.94 MiB. CPU was also within 0.01 ms of the
prior automatic 32K run. Treat this as a memory improvement. First use
of other cores can consume the deferred pages later. A game that uses
all cores may see little saving.

Sanitizer tests covered 3.6 million cache operations, chain recency and
repeated clears. The final patch also initializes metadata at construction
for the reserved invalid PC under both mappings. That addition passed the
400,000-operation capacity suite and linked in the ARM64 iOS app after the
device comparison. No valid PC uses the reserved value.

On M1 a separate private shortcut for four adjacent ARM shift and arithmetic
patterns preserved 3,002 guest rows and five dual-screen captures in Luigi.
Over refreshes 301–3000 emulation-thread CPU rose from 18.433 to 18.614 ms
and wall p99 rose from 30.620 to 31.768 ms. It remains disabled.

### Automatic vertex upload reuse on the SE3

For the measured 1× Luigi profile on iPhone14,6 and OS build 24B156,
automatic tuning now reuses identical vertex and index uploads alongside
prepared indices and the 32K decoded cache. The renderer can search unused
entries in the same upload bank for a byte match. Draw order stays unchanged.
The choice is scoped to the game worker and survives renderer reconstruction.
A memory warning disables the automatic policy for the session and drops
the CPU copies on the next vertex preparation. Explicit cache and upload
overrides keep their prior behavior.

Two independent pairs used fixed 100% clocks and speed settings, native
GLES, active audio and 3,000 submitted refreshes. The first used explicit
32K capacity with the control first. The second exercised automatic tuning
first, with deferred secondary core storage on both runs. A private control
switch suppressed only the automatic upload request. The devices started
nominal and ended fair. There were no skipped or coalesced submissions.
Both comparisons matched all 3,000 guest and graphics rows, 25 timing
windows and complete stacked RGBA captures at 960 and 3000.

| Measurement | Explicit control | Explicit reuse | Automatic control | Automatic reuse |
|---|---:|---:|---:|---:|
| Emulation-thread CPU ms | 15.039 | 13.179 | 15.012 | 13.312 |
| Process CPU ms | 16.209 | 14.371 | 16.171 | 14.502 |
| Submitted refreshes/s | 51.65 | 55.76 | 51.69 | 55.38 |
| Wall p99 ms | 26.123 | 23.363 | 25.845 | 23.841 |
| Peak ms | 73.343 | 79.993 | 73.940 | 77.658 |
| Audio underrun callbacks | 587/3718 | 286/3444 | 588/3714 | 312/3467 |
| End physical footprint MiB | 668.52 | 714.96 | 605.97 | 652.99 |

Emulation-thread CPU fell 12.4% and 11.3%. The automatic run used 47 MiB
more memory and its peak rose 3.72 ms. Sustained native speed remains open.
Upload accounting was identical in both pairs. Vertex upload bytes fell
from 24,143,975,936 to 335,203,072 and subimage calls from 3,043,788 to
153,435. These are renderer counters, not physical memory bus measurements.
The comparison tool's --verify-uploads option checks byte and texture totals
including reuse on every pooled upload interval. Sanitizer checks covered
32,343 upload matching cases, cache lifetimes and memory pressure. The
normal ARM64 app linked without the test controls.

A separate static code layout experiment on M1 matched all 3,002 Luigi
guest rows and five pairs of screen images. Process CPU rose from 19.633
to 19.680 ms, with 3.18% more cycles at 2401–2800. It stayed private.

### SE3 Luigi after upload reuse

The same binary ran the automatic profile with and without CPU category
timing and sparse renderer probes. All 3,000 draw rows, 25 guest windows,
pooled upload totals per refresh and dual-screen bytes at 960 and 3,000
matched. This checks two images per screen, leaving intervening pixels
unverified. The probes raised measured mean owner CPU from 13.312 to
13.552 ms per refresh in this pair.

During refreshes 2,401–2,800 the instrumented run averaged 20.978 ms
elapsed and 19.842 ms on the emulation thread. Guest CPU execution
including memory accounted for 10.713 ms and GPU command processing
on that same thread accounted for 8.202 ms. Together these explain
95% of owner CPU. Without the extra probes the same interval averaged
20.566 ms elapsed and 19.426 ms on the owner thread. The guest target
remains 16.713 ms per refresh.

Across the route 23,780 sampled draw submissions accumulated 76.664 ms
of thread CPU and 103.460 ms elapsed. The comparison tool rejects failed
sample clocks and reports observed totals only. Sampling is periodic,
phases can nest and the elapsed gap alone cannot identify a driver stall.

A second comparison enabled packed staging reuse with the extra probes
off. It passed the same row, window, upload and image checks. Vertex
preparation fell from 0.862 to 0.685 ms at 2,401–2,800, yet emulation
thread CPU rose from 19.426 to 19.478 ms there. Whole-route submission
rate moved from 55.38 to 55.49 Hz. Shader compilation at the peak alone
fell from 29.67 to 11.11 ms, confounding the peak improvement. One pair
does not establish a sustained gain. Staging reuse stays experimental.

### Initialize the selected cache mapping once

Eight-way CaraInterp sessions now select the mapping before the first
cache clear. Previously startup initialized four ways and immediately
cleared the same cache again for eight ways. A later change of mapping
still clears the cache. Capacity, invalidation and execution are unchanged.

On M1, two ABBA sequences used 24 warm allocations per condition per
leg. Median batch CPU time from core 0 construction through the first
Run fell from 109.09 to 75.17 microseconds for explicit 32K eight-way
caches. Four-way measured 81.22 and 81.26 microseconds. This is a small
one-time saving. Tests covered 24,576 capacity comparisons and 147,456
secondary-core comparisons, plus mapping changes and cache profiling.
The secondary-core harness performs the initial Step at 100% before
testing fractional clocks. These tests do not measure cold app launch,
gameplay speed or serialized game restore.

**Correction to the separate M1 deferred-cache trial.** We withdraw
both memory and timing results from the original pair and its reverse.
The private replay linked an older core allocator with a newer interpreter
whose cache layout was eight bytes larger. Matching guest rows and LCD
checkpoints cannot validate such a build. The Mac default remains unchanged.

The constructor test above allocates the interpreter directly in a freshly
compiled test object. For the SE3 diagnostics we separately verified the
dependency files and link maps for all four cache header consumers,
including the core allocator, on both sides of the deferral change.

### SE3 eight-way cache tag search

The A15 test binary contains NEON vector compares, mask combination,
horizontal sum and reverse-bit leading-zero count for the optional tag
search. The same binary ran the automatic 32K Luigi profile with the
switch absent and then enabled. The comparison requires full per-refresh
bookkeeping when CARA_FASTINTERP_SIMD_TAGS changes. All 3,000 rows,
25 guest windows, upload accounting and LCD bytes at 960 and 3,000 matched.

Owner CPU rose from 13.312 to 13.547 ms per refresh and from 19.426 to
19.904 ms at 2,401–2,800. Submission rate fell from 55.38 to 54.86 Hz.
Wall p99 moved from 23.84 to 23.73 ms while audio underrun callbacks
rose from 312 to 358. Both runs started nominal and ended fair. This
single pair offers no reason to enable the option by default.

### SE3 thermal comparison guard

The private narrowed NEON cache search matched all 3,000 draw rows,
25 guest windows, pooled upload counts and both dual-screen checkpoints
in Luigi. The phone reached serious thermal state at refresh 2,820.
The run completed between host polls, so we discarded the timing and
cancelled the following GPU trial. The NEON default remains unchanged.

For runs with CARA_TEST_THERMAL_START=1 the comparison now checks for
a nominal start and a nominal or fair finish. The standard app records
endpoints. When diagnostic builds include power-temp.txt the tool also
checks every 60-refresh sample and rejects gaps, serious or critical
states and mismatched coverage. Use --require-thermal-history to reject
endpoint-only pairs. Sampling cannot rule out excursions between checks.

### Corrected M1 deferred-cache replay

We rebuilt all six translation units that depend on the cache layout,
checked the header dependencies and verified the allocator size in ARM64
assembly. A single executable ran Luigi with eager and deferred secondary
cache initialization in both orders. All four cores retained 32,768 slots
each. Only core 0 decoded blocks. Both pairs matched 3,002 guest records
and all five dual-screen checkpoints at fixed 100% timing with no skips.

| Run order | Peak footprint MiB, eager → deferred | Process CPU ms, eager → deferred | Wall p99 ms, eager → deferred |
|---|---:|---:|---:|
| Deferred first | 854.36 → 798.42 | 20.741 → 21.842 | 58.167 → 70.612 |
| Eager first | 858.64 → 794.95 | 22.041 → 21.649 | 69.724 → 70.240 |

Timing covers refreshes 301–3,000. Thermals stayed nominal but host load
varied. Peak footprint fell by 55.94 and 63.69 MiB. Process CPU rose
in both comparisons at 2,401–2,800, from 23.675 to 25.931 ms and from
25.296 to 26.218 ms. The Mac default stays eager.

A separate private M1 trial batched repeated vertex shader uniform writes.
The shortcut activated and matched the same guest records and checkpoints.
Process CPU moved from 21.395 to 21.415 ms overall and from 25.517 to
23.991 ms at 2,401–2,800. This single pair gives no whole-route win.
On SE3 the shortcut activated, but the phone reached fair thermal state
by refresh 1,920 and the early cutoff stopped the trial. We have no
accepted SE3 speed comparison for this shortcut.

### Live timer deadlines at block transitions

The CARA_FASTINTERP_POISON_TEST fixture now also exercises a memory-mapped
read that shortens a running block's timer budget to zero. The load must
return its value and the branch must update the PC, but the already linked
successor must remain unexecuted. All ten combinations of 25%, 75%, 100%,
133% and 400% clocks with secondary linking off and on passed on M1.

A private signed budget comparison removed a branch at the unit clock.
It passed the deadline tests and matched all 3,002 Luigi guest rows and
five dual-screen checkpoints at 100%. During refreshes 2,401–2,800
instructions fell from 183.578 to 182.786 million per refresh, but cycles
rose from 67.109 to 67.341 million. Process CPU over 301–3,000 rose from
19.582 to 19.642 ms per refresh. The original budget check stays in use.

### Distinguishing CPU cost from frame pacing on A15

For 1,560 SE3 Luigi refreshes the private vertex uniform shortcut ran
second in the same binary. Both runs stayed nominal. The 1,560 guest
and draw rows, 13 guest windows, upload accounting and full LCD bytes
at 960 and 1,560 matched. This shorter route excludes the late scene
at 2,401–2,800.

| Metric | Control | Repeated uniform writes batched |
|---|---:|---:|
| Emulation-thread mean CPU ms | 11.357 | 11.235 |
| Emulation-thread p99 CPU ms | 18.381 | 17.916 |
| Process mean CPU ms | 12.503 | 12.384 |
| Wall p99 ms | 21.601 | 25.449 |
| Peak wall ms | 70.410 | 61.562 |
| Submissions per second | 58.45 | 58.74 |
| Audio underrun callbacks | 62 | 54 |

At refreshes 1,015–1,134 emulation-thread CPU fell from 16.751 to
16.502 ms. Across 350–499 the number of intervals at least 25 ms rose
from zero to eight. At 398, wall time rose from 16.584 to 25.449 ms
while emulation-thread CPU fell from 11.134 to 10.939 ms. Presentation
and pacing waits can land on opposite sides of the refresh timestamp.
The trace cannot establish missed display refreshes. One short pair with
worse wall p99 does not justify enabling this shortcut.

Use tools/compare_ios_refresh.py with --interval 1015 1134 to measure
the same inclusive refresh range on both sides. It checks all guest and
draw rows, including those outside the selected range. For pooled uploads
and instrumented thermal runs add --verify-uploads --require-thermal-history.

### M1 lookup and block-transition comparisons

With matching cache layouts and a single binary, narrow NEON tag lookup
changed mean emulation-thread CPU from 19.787 to 18.749 ms per refresh
over 301–3,000. Reversing the order changed it from 18.456 to 18.890 ms.
At 2,401–2,800 both pairs were about 0.5% slower. Scalar lookup stays
enabled. Separately, forwarding the observed block pointer and removing
duplicate validated successor checks cut late-scene instructions by
0.66%, but cycles rose 1.23% and overall process CPU rose from 19.538
to 19.675 ms. Each comparison matched 3,002 guest rows and five pairs
of LCD checkpoints. Neither experiment changed the Mac defaults.

### Apple Silicon 12- and 16-word vertex uniform experiment

A separate M1 packet census found that vertex uniforms accounted for
15,264,000 of 29,397,701 declared command words at Luigi refreshes
2,401–2,800. A static handler specialized the common 12- and 16-word
Float32 packets. The test suite passed 1,417 cases and 7,137 serialized
per-word comparisons. The shortcut remains private.

On M1, process CPU over 301–3,000 moved from 19.856 to 19.696 ms per
refresh in a single control-first comparison, but process CPU p99 rose
from 27.073 to 27.812 ms. At 2,401–2,800 task instructions fell 2.03%
while cycles rose 0.39%. All 3,002 ledger rows and five dual-LCD captures
matched. For instrumented Mac pairs, tools/compare_native_replay.py
--task-counters checks matching intervals and reports cycles, retired
instructions, performance-core tick share and interrupt wakeups. These
are whole-task measurements and include any warmup in each recorded
counter interval.

On SE3 the candidate ran first. All 1,560 rows, 13 guest windows and
two dual-LCD checkpoints matched. Thermal samples stayed nominal. Mean
emulation-thread CPU fell from 11.275 to 11.208 ms and wall p99 from
22.971 to 21.338 ms. The peak rose from 72.011 to 80.138 ms. Submissions
were 58.92 versus 58.90 Hz and both had 46 audio underrun callbacks.
This short test excludes 2,401–2,800 and establishes no sustained gain.

### M1 vertex uniform rows and upload ownership

[CitroGX's row comparison](https://github.com/EstebanPdN/CitroGX/blob/69a0e339/src/painter.cpp#L286-L304)
suggested measuring the first and last changed row. Two diagnostic Luigi
replays matched 3,002 guest rows and five dual-screen checkpoints. The
following counts cover refreshes 2,401–2,800. They measure opportunities
without establishing any gameplay speedup.

All 277,455 draw attempts reached accelerated draws. Cara's existing
consecutive reuse skipped 114,477 uploads. Three more identical blocks
needed restoring on wrap. Of 162,975 draws with changes, 84,244 fit
within four consecutive rows. Boolean values changed on 6,360 draws.
Ignoring them would underestimate the span of a complete update.

The 162,978 vertex uploads copied 288.47 MiB and advanced 318.32 MiB
with alignment. A hypothetical first-to-last changed span including
metadata and the three restores totals 76.83 MiB. That assumes writable
storage containing the previous values. A fresh mapped range has no
such guarantee, and earlier ranges can still be in use by the GPU.

We checked earlier uploads for exact equality within the same buffer
generation. There were zero additional matches in the heavy scene.
A separate model that adjusted write positions for reuse still needed
167,745 maps and 162,978 vertex range bindings with full-generation
history. Over 1–3,000 it avoided only 10,011 of 847,804 maps. The
baseline model reproduced the renderer's maps, bindings, advances and
wraps on all 3,001 recorded frames. No renderer default changed.
