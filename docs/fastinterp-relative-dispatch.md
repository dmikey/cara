# Apple ARM64 dispatch experiment

Cara uses indexed dispatch by default. To compare relative threading, configure a separate build with `-DCARA_FASTINTERP_RELATIVE_DISPATCH=ON` and leave compact records off. This is a build option. It generates no executable code at runtime.

## Dispatch and safety

The 20-byte record retains the semantic opcode. After picking the normal or unconditional handler, the decoder replaces the 16-bit table index with a distance in AArch64 instruction words from the lowest handler address. On M1 the new target calculation compiled to a halfword load, a shifted add and an indirect branch. The indexed path needs an additional table lookup.

The interpreter collects labels from its own relative implementation once, before decoding. If any address is null, unaligned or more than 65,535 words from the base, the entire interpreter uses indexed dispatch. The 16-byte compact format always uses indices because its opcode shares that field. The decoder link signature includes the dispatch mode. Offsets are process-local and never belong in a save or an on-disk cache.

Run the following in each macOS build directory. Check for `Relative dispatch active: 1` in the enabled build. A successful fallback is not a direct-threading benchmark.

```sh
set -e
cmake --build . --target cara-fastinterp-self-test cara-fastinterp-decoded-record-self-test
bin/cara-fastinterp-decoded-record-self-test
for test in AL_DISPATCH DECODED_METADATA LDR_PAIR LDR_CMP_BRANCH VLDR_PAIR SHORT_VECTOR PC_BOUNDARY BL_RUN BLX_LINK SECONDARY_LINK LDM_PC SCALAR_DOUBLE; do
    env "CARA_FASTINTERP_${test}_TEST=1" bin/cara-fastinterp-self-test
done
for test in LDR_PAIR LDR_CMP_BRANCH VLDR_PAIR; do
    env CARA_FASTINTERP_LDR_PAIRS=1 CARA_FASTINTERP_LDR_PAIR_CENSUS=1 \
        CARA_FASTINTERP_LDR_CMP_BRANCH=1 CARA_FASTINTERP_VLDR_PAIRS=1 \
        "CARA_FASTINTERP_${test}_TEST=1" bin/cara-fastinterp-self-test
done
```

## Gameplay evidence

These measurements cover private prototype builds with additional trace, flag and graphics optimizations held constant within each comparison. Main has a newer record layout. The gameplay numbers guide the default choice and do not measure the exact mainline binary. CPU is process time per refresh. Wall p99 uses nearest rank. All replays used 100% guest CPU, 100% speed cap and frame skip off.

### M1 · A Link Between Worlds

Warm OpenGL at 1×, two runs per interpreter variant around one JIT reference, refreshes 301–3000. Both screens matched at five checkpoints and the guest replay ledgers agreed. Instructions were sampled over refreshes 2400–2800.

| Engine | CPU ms | p99 ms | Million instructions per refresh |
| --- | ---: | ---: | ---: |
| Indexed | 6.551 | 16.705 | 42.07 |
| Relative | 6.614 | 16.711 | 42.18 |
| JIT | 5.093 | 16.710 | 28.87 |

In the narrower counter window, indexed cost 1.789 ms more process CPU than JIT. The emulation thread accounted for 1.793 ms of the difference, including 1.778 ms in user mode. Other threads offset about 0.004 ms. This does not separate instruction handlers from other work on that thread.

A separate four-register transfer trial reduced instructions by 0.44% while raising CPU from 6.902 to 6.950 ms. It stays out of the implementation. A 64-byte backend read at refresh 1288 took 20.11 ms in that trial and 21.38 ms in the JIT reference. Those wall times include any waiting inside the backend. They do not explain the steady CPU difference.

Across the full interval the indexed process gap was 1.458 ms. In nonoverlapping 300-refresh windows the largest gap was 1.842 ms at 2701–3000, with 143.5 draws per refresh. The opening window at 301–600 had 161.6 draws per refresh but a smaller 1.444 ms gap. Prioritize end-of-replay guest work when profiling this difference. Draw count alone does not predict it.

### iPhone SE (3rd generation) · unplugged

Native GLES at 1×, 32K decoded blocks, Wi-Fi, no charger. Nine private replays included three first passes with different shader histories. The table uses one pair per game with matching shader source archives, including the opening refresh. Time spent preparing shaders can still differ. Each Kirby and Link replay covered 3,000 refreshes and each race covered 960.

| Title | Shader pairs | Dispatch | FPS | CPU ms | p99 ms | Worst ms |
| --- | ---: | --- | ---: | ---: | ---: | ---: |
| Kirby Planet Robobot | 449 | Indexed | 59.708 | 6.813 | 23.418 | 87.101 |
| Kirby Planet Robobot | 449 | Relative | 59.804 | 6.928 | 24.312 | 43.594 |
| A Link Between Worlds | 31 | Indexed | 59.814 | 6.651 | 19.553 | 49.570 |
| A Link Between Worlds | 31 | Relative | 59.795 | 6.590 | 19.412 | 64.893 |
| Mario Kart 7 | 39 | Indexed | 59.730 | 6.535 | 19.256 | 60.323 |
| Mario Kart 7 | 39 | Relative | 59.706 | 6.432 | 19.178 | 66.854 |

The replay plans, guest work windows, draw counts and LCD swaps agreed. Both LCDs matched byte for byte at 2200 and 3000 in Kirby and Link, and 230 and 960 in Mario Kart. This checks those frames only. Thermal readings stayed nominal. The battery gauge moved from 60% to 55% during the sequence, too coarse to compare energy per mode.

The original indexed Mario Kart run had no prepared pairs and took 1454 ms on its first refresh. The warm indexed repeat took 60 ms. Do not credit the first-run difference to relative threading. None of the matched phone runs reached 16.7 ms p99.

## Mainline code generation check

The relative template initially caused Clang to outline operand helpers capturing the instruction pointer by reference. The common dispatch sequence added an explicit pointer increment and store. Inlining those two helpers in the opt-in configuration restored 155 pre-indexed halfword loads in the M1 relative executor and 155 in the iOS ARM64 object. This adjustment came after the phone replays.

On M1 the standard 22,000-case differential test passed. The suites above produced identical output apart from the active-mode indicator. For a synthetic comparison, run `CARA_FASTINTERP_MEMORY_BENCH=1 bin/cara-fastinterp-self-test` in each build. Across three interleaved repetitions per build, median elapsed time improved 0.5–5.2% across six fixtures relative to the first template. Five transfer fixtures still took 1.8–5.0% longer than indexed dispatch. The conditional breakpoint loop was 1.1% faster. Keep indexed dispatch as the default.
