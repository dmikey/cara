# M1 native Metal restoration: measured CPU savings, startup outlier retained

The restored private Metal profile reduced matched-window process CPU from **20.432 to 17.947 ms per refresh (12.16%)**, with identical guest work and exact selected pixels versus baseline Metal. Both restored repeats were below both baseline repeats by more than baseline CPU drift. Retired task instructions fell **13.57%**, and both whole-process CPU totals also improved.

This is **not a Metal-over-OpenGL win or a complete startup fix**. Restored Metal still used **1.328 ms/ref more process CPU than OpenGL** in the matched window. One restored run took **100.479 seconds** and had a **19.021-second refresh 516**, despite lower process CPU; that result remains in every table. The second restored run took54.707 seconds. We cannot attribute the outlier to a specific compiler, GPU wait or scheduler event from these recordings.

## Workload and source

Apple M1, JIT with all four guest cores, **Luigi lab INTRO with green ghosts**, native 1×, fixed 100% guest CPU/timers, SDL sound, frame skip off and 100% speed cap. One normal-boot 3000-refresh input schedule presses A from 60 through 2850 in 150-refresh steps, releasing six refreshes later. The primary comparison is exactly 400 refreshes,2401–2800. Captures at 800/1600/2400/3000 show the **lab INTRO with green ghosts**, with a flat purple lower panel at 2400; this does not cover a settled Gadd conversation, mansion Gate/fog traversal or all later scenes.

All cases start with a fresh private shader cache and the same complete authentic system CFG file, so they represent one virtual console. No state, save archive, shader cache or fingerprint bypass is copied. The driver's private cache is preserved and its warmth is unknown; fresh Cara caches do not establish cold-driver timing. Public OpenGL/GLES selection and defaults remain unchanged.

| Binding | Exact value |
|---|---|
| Public source base | `292147c7b957c5cdfd3f7e4aa3e0dda017296b98` |
| Baseline plus identical verification/QoS | `c6fddb355262c3ad75114041793844a016115cb5` |
| Restored profile plus same verification/QoS | `9b439b80e057c1783359e50b119a9f7ed9268de5` |
| Final source manifest SHA256 | `294307124552ea518fc748dabc47c8205f2d9e4fcea28cbbcef3e44e8d0770f4` |
| Runtime READY SHA256 | `e65f9ccb95e308b018563fccd1726271c982d06a4a89791410717726d27a65f9` |
| Actual report SHA256 | `1bc0382a62f12e873982fae12bbef1db4358fdb2b7f04dda80baec0ef7874310` |
| Independent analysis SHA256 | `9b069dcbb9413e58cd84257b28803175f79af3f9234730fa0c0b3d151fbcc36c` |


| Product | Executable SHA256 | Normal generated state fingerprint |
|---|---|---|
| baseline-gl | `2847f69bb4e371e92ffb34f46619117c595a13cc7a4ab62b37b666258c05050b` | `6e9dfb1ec56fedad208a1be53034e77623dadafb60299a6303ef007256e046d7` |
| baseline-metal | `b04a73396fa484f4fab252ccfa73d6b1e55f0f67aca9455b4c367122f27c4c14` | `6e9dfb1ec56fedad208a1be53034e77623dadafb60299a6303ef007256e046d7` |
| restored-metal | `bf1077261cea2038a40ce46dac5cefb3a30f5cefdcdf2ee48d8059f133a453ee` | `44b4a6df9266b3caaa5cd0c8332be9025413b9a6b5e91ff2710a39612e69746a` |

All three final audit bindings are in the companion JSON. The two Metal products bundled identical GPU libraries; changing the host CPU bookkeeping did not replace the GPU shader source.

The baseline is actual current-main renderer code plus the same passive replay hooks, latency activity and QoS—not the restored binary with flags switched off. The candidate restores checked row gathers, publication-coverage reuse, sealed native publication proofs, compatible first-draw color import adoption, deferred private lookup and proven depth-clear reuse. Original GPU work, ownership, validation, failure propagation and visibility requirements remain present. Rejected worker, heap, join, direct-export and residency policies stay disabled.

## Matched400-refresh CPU

CPU milliseconds are summed across process threads and can exceed frame wall time. User/kernel values come from actual task-counter deltas with the recorded125/3 timebase; observations are not atomic with ledger reads. Paired-live threads are a cross-check, not a replacement for lifetime wait4.

| Case | Backend | Process ms/ref | Owner ms/ref | User ms/ref | Kernel ms/ref | Task instructions/ref (M) | P-core CPU fraction | Paired-live ms/ref |
|---|---|---:|---:|---:|---:|---:|---:|---:|
| G1 | OpenGL | 16.489300 | 9.223606 | 14.598841 | 1.890458 | 113.162356 | 99.140% | 16.489145 |
| B1 | Metal baseline | 21.078988 | 15.953103 | 16.334878 | 4.744101 | 142.606374 | 95.730% | 21.078975 |
| S1 | Metal restored | 17.919900 | 13.574256 | 13.823600 | 4.096313 | 123.174568 | 98.830% | 17.919930 |
| S2 | Metal restored | 17.973835 | 13.594471 | 13.848275 | 4.125557 | 123.277230 | 98.824% | 17.973840 |
| B2 | Metal baseline | 19.784795 | 15.315824 | 15.607884 | 4.176914 | 142.527153 | 98.866% | 19.784842 |
| G2 | OpenGL | 16.748877 | 9.366078 | 14.820409 | 1.928473 | 113.284831 | 98.996% | 16.748700 |

Baseline process CPU drift was 1.294193 ms/ref; restored drift was 0.053935. The nearest restored/baseline separation was 1.810960 ms/ref, exceeding baseline drift. Owner CPU dropped 2.050100 ms/ref; task user CPU dropped 2.135443. Task instructions fell from 142.566763M to 123.225899M per refresh; their separation also exceeded baseline instruction drift. These observations support reduced CPU work rather than merely moving it to another process thread.

The mean kernel reduction was only 0.349573 ms/ref, with 0.567186 baseline kernel drift; its separation did **not** exceed control drift. B1 spent95.730% of observed CPU time on performance cores, compared with 98.830%/98.824% for S1/S2 and 98.866% for B2. Scheduling was not perfectly matched, so the CPU result should be read together with the much lower retired-instruction counts. Paired-live thread cohorts had no start-only/end-only IDs or unavailable rows over the ROI; their sum agreed with process CPU within0.000178 ms/ref. The task CPU/ledger boundary skew remained reported, up to about 5.17 µs over the entire400-refresh interval.

OpenGL averaged16.619089 process ms/ref; restored Metal17.946868, an **8.0% aggregate CPU gap**. The split is informative: restored user CPU was 0.873687 ms/ref lower than OpenGL, while kernel CPU was 2.201469 ms/ref higher. Owner-thread Metal CPU remained4.289522 ms/ref higher, while non-owner CPU was 2.961743 lower. This identifies a remaining task/kernel and thread-placement gap, not a specific syscall or proof that moving encoding threads would eliminate it. There are no direct GPU-utilization or physical GPU-execution measurements here.

## ROI elapsed and tails

| Case | Mean ms | p50 ms | p99 ms | Worst ms / refresh | Slowest120 mean ms / ending refresh |
|---|---:|---:|---:|---|---|
| G1 | 16.611224 | 16.666896 | 17.268917 | 18.537875 / 2401 | 16.676935 / 2723 |
| B1 | 17.613333 | 17.352729 | 22.337667 | 26.486584 / 2440 | 18.539006 / 2520 |
| S1 | 16.797012 | 16.813105 | 17.702083 | 17.801834 / 2732 | 16.894950 / 2774 |
| S2 | 16.789460 | 16.813437 | 17.666375 | 17.847916 / 2440 | 16.882660 / 2784 |
| B2 | 17.174358 | 17.175646 | 19.031791 | 19.196541 / 2798 | 17.303668 / 2799 |
| G2 | 16.606181 | 16.667124 | 17.171708 | 17.423292 / 2632 | 16.677105 / 2754 |

Both restored ROI means and tails were lower than both baselines, but their separation did **not** exceed baseline elapsed/p99/worst repeat drift. The restored mean was 16.793236 ms/ref versus OpenGL16.608703; this does not establish sustained100% speed or generally smoother gameplay. CPU savings and frame-tail evidence remain separate claims.

## Whole process and full-ledger hitches

Whole CPU is exclusive wait4 user+kernel, including exited threads. Native wall is launch→observed reap, excluding preparation/inventories/post-exit analysis. GL actually ended at 3001, Metal at 3000; raw lifetime values are preserved without silently normalizing the extra GL refresh away. The full-ledger values cover actual recorded refreshes and omit some native setup/teardown, so they are not added to lifetime wall.

| Case | Terminal | Native wall s | Wait4 user s | Kernel s | Total CPU s | Full-ledger p99 ms | Full worst ms / refresh | Full slowest120 ms / end |
|---|---:|---:|---:|---:|---:|---:|---|---|
| G1 | 3001 | 61.834918 | 46.372281 | 6.177413 | 52.549694 | 46.576167 | 2284.536625 / 516 | 45.588724 / 546 |
| B1 | 3000 | 56.087556 | 44.682403 | 12.518166 | 57.200569 | 25.105791 | 1088.454625 / 516 | 33.348323 / 634 |
| S1 | 3000 | 100.478880 | 40.181176 | 12.314895 | 52.496071 | 26.984584 | 19021.254667 / 516 | 233.974246 / 634 |
| S2 | 3000 | 54.707063 | 39.466891 | 12.124364 | 51.591255 | 25.322083 | 1071.486208 / 516 | 32.677361 / 634 |
| B2 | 3000 | 55.577975 | 44.198697 | 12.173880 | 56.372577 | 25.139416 | 1056.767041 / 516 | 32.974274 / 634 |
| G2 | 3001 | 61.019356 | 45.847125 | 6.097198 | 51.944323 | 39.966583 | 2301.075750 / 516 | 45.644938 / 547 |

Both restored lifetime CPU totals were below both Metal baselines. Their mean was 52.043663s versus 56.786573s, a4.742910s / 8.35% reduction; nearest separation3.876506s exceeded baseline lifetime CPU drift0.827992s. This comparison has identical3000 terminal refreshes. It does not rescue the elapsed result: restored wall times were 100.478880s and 54.707063s versus baseline56.087556s and 55.577975s. No startup-latency win is claimed.

### S1 outlier localization

S1 exceeded S2 native wall by 45.771817s but process lifetime CPU by only 0.904816s. Of the common ledger's45.029665s extra elapsed time, only 0.003021s was in the400-refresh primary ROI;45.026645s was outside it. The ledger accounts for the delay rather than placing it solely in teardown or analysis.

| Refresh | S1 elapsed ms | S2 elapsed ms | S1 process CPU ms | S2 process CPU ms | S1 owner CPU ms | S2 owner CPU ms |
|---|---:|---:|---:|---:|---:|---:|
| 516 | 19021.254667 | 1071.486208 | 1545.084000 | 1119.716000 | 1060.107625 | 1060.423458 |
| 2089 | 6749.561916 | 378.563708 | 551.621000 | 397.087000 | 384.113625 | 375.284958 |
| 1267 | 5346.144500 | 313.532542 | 454.749000 | 326.461000 | 316.649875 | 311.138209 |
| 523 | 5352.033125 | 354.470958 | 470.851000 | 355.849000 | 344.516833 | 341.988708 |
| 2857 | 3771.917583 | 239.368667 | 328.974000 | 246.182000 | 237.229167 | 236.053583 |
| 2269 | 3280.650375 | 339.584125 | 422.592000 | 347.278000 | 339.946541 | 332.089750 |

At refresh 516, S1 used about 1.545s process CPU during19.021s elapsed; its owner CPU was 1.060s, almost the same as S2's1.060s. Similar elapsed-versus-CPU separation appears at the other large spikes. Pipeline-ready/background-specialization messages occur around retained log gaps, but logging gaps are not API timings and include intervening execution/pacing. No timed compile/PSO/wait breakdown or frame-aligned scheduler capture identifies the cause. Host snapshots showed substantial background mediaanalysisd activity, but those sparse snapshots do not prove it caused any particular pause. Do not label the delay exclusively shader compilation, GPU idle, driver-cache coldness, or scheduling without further evidence.

## Correctness and coverage

All six cases exited0 without forced cleanup, were exclusively reaped and left no owned session members. Installed apps and their original data remained unchanged. Every shared refresh 0..3000 matched guest PCs, ticks, global ticks and all seven work counters. The ROI performed 278,153 draw requests, 4,782 command lists, 4,782 display transfers, 3,985 texture copies and 6,376 fills in every case, with zero software-vertex or skipped-draw deltas. Whole SDMC/NAND/sysdata contents and directory/absence identity matched exactly after normal execution.

Restored and baseline Metal matched both selected RGB LCD images at 800/1600/2400/3000; their repeats matched as well. OpenGL repeats were exact. Cross-renderer images were **not** exact: upper-screen RGB MAE ranged0.097743–0.303108, with maximum channel differences1/3/65/58 at the four checkpoints. Lower screens differed by nine RGB channels at 800 (MAE0.00015625, max4), then were exact at 1600/2400/3000. These bounds are recorded, not normalized away; selected captures are not all-frame or whole-VRAM proof.

Both restored runs witnessed checked row gathers and first-draw color-import adoption. Native publication proofs reported 56,655 batches and 12,062,610 original duplicate status calls saved in each run. That is host validation bookkeeping avoided by the sealed proof, not guest GPU work omitted. Coverage/deferred lookup/proven depth-clear features remain a source-bound bundle; this experiment does not assign an isolated benefit to each flag.

## Preserved failures and build corrections

The original build supervisor misclassified Ninja's owned job process groups as foreign compilers and stopped the build. Its logs/graph remain preserved. The replacement checks actual POSIX session identity, keeps foreign-process and installed-app exclusion, and passed one new synthetic subgroup/foreign-session fixture before resuming the incomplete target.

PR142's generator drift predated this restoration: eight EXT timer-query calls already existed in public 292 source but their shared queue enum/storage/dispatch wrappers were absent. Regeneration changes real production structures, so the same five-file CI correction was integrated into both variants and all three products were incrementally rebuilt/re-audited with normal fingerprints. The collector fixture gained the real FrameTiming include. Its initial local run then failed before collector code because raw Xcode27 clang++ had no explicit SDK libc++ path; the corrected local shim used the exact successful engine compiler/SDK and passed the unchanged actual collector test with ASan/UBSan.

The first runtime bracket stopped correctly after native G1/B1 because separate fresh consoles generated different legitimate CFG IDs. S1/S2/B2/G2 were never run. Only16 bytes differed, inside the two consoleID payloads and their inline random-number field; every other config byte matched. The new prospective bracket uses the complete authentic G1-generated32,768-byte config (`4a485a0e…`) for all cases. Its frozen basis is 0444 and each private copy is writable 0600, permitting normal CFG writes. No state/save/cache/header bypass, byte exclusion or normalization was introduced. The old failure is preserved and none of its measurements are combined with this bracket.

## Reproducing the source and profiles

The control is available as the readable [source patch](m1-metal-restoration-20261202-control.patch) against public292. Patch SHA256 is `263f65772d3d11364b68da808fa96d99fabbb9c290f8b1ba834ea5276587f6a4`; its resulting tracked tree is `27f5358c642a3287a7cd83d4ecb8a6e0af3bb78d`, exactly the original c6 control tree. A new local commit has different metadata/SCM and binary hashes; do not claim it is the original recorded binary. All fingerprints must be generated normally by CMake, without copying headers or loading foreign states. The private exact-commit Git bundle is retained separately; the public patch contains source only, with no ROM, configuration or state data.

From a Cara checkout containing this documentation, the following prepares separate source trees:

```sh
git fetch origin 292147c7b957c5cdfd3f7e4aa3e0dda017296b98 9b439b80e057c1783359e50b119a9f7ed9268de5
git worktree add --detach ../cara-metal-control 292147c7b957c5cdfd3f7e4aa3e0dda017296b98
git -C ../cara-metal-control apply --index "$PWD/docs/m1-metal-restoration-20261202-control.patch"
test "$(git -C ../cara-metal-control write-tree)" = 27f5358c642a3287a7cd83d4ecb8a6e0af3bb78d
git -C ../cara-metal-control commit -m "Reproduce the recorded Metal control source tree"
git worktree add --detach ../cara-metal-restored 9b439b80e057c1783359e50b119a9f7ed9268de5
```

Use full Xcode, arm64 macOS, SDL2/libpng and the project's CMake/Ninja tools. These Release builds use generic arm64, CPU JIT on, shader JIT off, LTO/PGO off and the builder's pinned shader compiler revisions. Keep the SDK and dependency versions identical between trees. The actual recorded build used the MacOSX27.2 SDK.

```sh
export DEVELOPER_DIR=/Applications/Xcode.app/Contents/Developer
python3 ../cara-metal-control/tools/build_native_metal.py mac --cpu-jit --jobs 2 --prefix-path /opt/homebrew --build-dir "$PWD/work/m1-control"
cmake --build "$PWD/work/m1-control" --target cara --parallel 2
python3 ../cara-metal-restored/tools/build_native_metal.py mac --cpu-jit --jobs 2 --prefix-path /opt/homebrew --build-dir "$PWD/work/m1-restored"
```

For a single normal-boot reproduction, close installed Cara apps and choose a **new** private guest directory. Use a system config created by Cara during an ordinary boot, identical for control/restored runs; copying this configuration does not load an emulated state. The original experiment's entire config SHA was `4a485a0ee58ba7998267b3e510300c2d19037addea47a9a07d5eb3f170155134`. A different common config is a new workload. Set these paths and run the same launcher for each profile:

```sh
export REPRO_SOURCE="$PWD/../cara-metal-restored"
export REPRO_BUILD="$PWD/work/m1-restored"
export REPRO_PROFILE=mac_metal_restored_profile.json
export REPRO_ROM="/path/to/your/Dark Moon USA.3ds"
export REPRO_CONFIG="/path/to/a/Cara-generated/system/config"
export REPRO_GUEST="$PWD/work/new-private-normal-boot"
python3 - <<'PYCODE'
import json, os, shutil
from pathlib import Path
src=Path(os.environ['REPRO_SOURCE']).resolve()
build=Path(os.environ['REPRO_BUILD']).resolve()
guest=Path(os.environ['REPRO_GUEST']).resolve();guest.mkdir(parents=True,exist_ok=False)
config=guest/'nand/data/00000000000000000000000000000000/sysdata/00010017/00000000/config'
config.parent.mkdir(parents=True);shutil.copyfile(os.environ['REPRO_CONFIG'],config);config.chmod(0o600)
(guest/'inputs.txt').write_text(''.join(f'{f} down A\n{f+6} up A\n' for f in range(60,2851,150)))
env={k:v for k,v in os.environ.items() if not k.startswith(('CARA_','DYLD_'))}
env.update(json.loads((src/'tools'/os.environ['REPRO_PROFILE']).read_text()))
env.update(CARA_USER_DIR=str(guest),CARA_CPU_BACKEND='jit',CARA_NATIVE_DIAGNOSTICS='1',
    CARA_NATIVE_SCRIPT_ONLY_INPUT='1',CARA_NATIVE_REPLAY_LEDGER='1',
    CARA_NATIVE_REPLAY_TASK_COUNTERS='1',CARA_NATIVE_REPLAY_THREAD_CPU='1',
    CARA_NATIVE_REPLAY_BOUNDARY_SIGNPOSTS='0',CARA_PROFILE_GUEST_CPU_PERCENT='100',
    CARA_MAX_SPEED_PERCENT='100',CARA_COMPAT_CAPTURE_INTERVAL='800',CARA_PAUSE_ON_FOCUS_LOSS='0',
    CARA_MAC_METAL_LEARN='0',CARA_METAL_PIPELINE_LEARNING='0',CARA_METAL_FRAME_COST='0',
    CARA_METAL_EARLY_PROFILE='0',CARA_METAL_VERTEX_FALLBACK='0',
    CARA_METAL_RUNTIME_TEV='1',CARA_METAL_GENERAL_FRAGMENT='1',CARA_METAL_QUEUE_POLICY_REPORT='1',
    CARA_METAL_RETIRE_CACHED_INPUTS_AT_RECORD='0',CARA_METAL_COLOR_EXPORT_IN_PLACE='0',
    CARA_METAL_REUSE_PREVIOUS_VS_UNIFORM='0',CARA_METAL_FUSED_RETILE_RESTORE='0')
binary=build/'bin/cara-metal-rom.app/Contents/MacOS/cara-metal-rom'
os.execve(binary,[str(binary),os.environ['REPRO_ROM'],'3000'],env)
PYCODE
```

For control, select `../cara-metal-control`, `work/m1-control` and `mac_metal_baseline_profile.json`, with a different new private guest directory and the same complete config. This single-run command reproduces the profile/input setup; it does not replace the released six-case ownership, original-data, wait4 and full parity harness. Do not repeat the completed experiment automatically or interpret a lone run as a matched performance result. Numeric results and source bindings are available in [the companion JSON](m1-metal-restoration-20261202.json).

## Reproduction and remaining work

The bound runner lives with the retained artifacts at `/private/tmp/cara-m1-resume-20261202/integration-runner`; actual closed cases are under `runtime-fixed-console-1`. Exact per-case launch argv/environment, binary hashes, normal fingerprints, raw ledgers, task/thread CSVs, captures, persistent inventories, host snapshots and wait4 receipts are retained. `RESULTS.json` preserves the numeric analysis without requiring another native run. Controls use the baseline profile; restored cases use `tools/mac_metal_restored_profile.json`. Both use the same JIT/clock/sound/pacing settings and normal-boot input schedule.

The demonstrated result is lower CPU work for this profile and scene. Remaining priorities are the unexplained first-use elapsed spikes and the roughly2.20ms/ref extra kernelCPU versus OpenGL. A further experiment needs a separately reviewed attribution plan; this completed bracket is not rerun automatically. Public GL/GLES selection stays unchanged and no across-title, FastInterp-device, universal compatibility or all-Metal-is-faster claim follows from the JIT M1 result.
