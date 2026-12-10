# M4 FastInterp linear-transfer comparison, 2026-12-10

The retained bytes-only Metal transfer path passed the physical M4 correctness pair. A single matched bracket found a small process-CPU saving, but did not establish an emulation-thread win beyond control drift or remove the late frame dip. It remains private/default OFF. This does not establish Metal beating GLES.

## Reproduction and scope

Measured source `fdf6e08814cecc9f4541758f03f6e3f7fa0881e2`; separately signed bundle `com.dmikey.cara.m4transfer`, version `1210.1`. Actual iOS build audit confirms both CPU JIT and shader JIT disabled. Same executable selects native Metal (no EAGL context) or native GLES3. Every core completed result code 0, then the harness explicitly terminated its own idle UIKit process and confirmed it gone. No natural process-exit claim. Public apps/defaults were not changed.

Normal boot of the local USA Dark Moon cartridge for 3,000 refreshes: nineteen A presses at 60..2760 step150, each held six refreshes. This covers title, intro and Gadd lab, **not full mansion Gate traversal**. Fixed authentic console config SHA256 `4a485a0ee58ba7998267b3e510300c2d19037addea47a9a07d5eb3f170155134`; fixed benchmark RTC. FastInterp, guest CLK100, all four timers, audio on, native1x, 100% speed cap, frame skip/adaptive CPU off, full GPU vertex/reference/quaternion work, CPU vertex fallback off.

Retain M4 AppleMetalDefaults queue/upload policy; packing and cache24 ON; rejected fragment/query caches OFF. Toggle only `CARA_METAL_LINEAR_COLOR_BYTES_ONLY=0/1` within Metal. First diagnostic OFF/ON pair; then fine-counters-off GLES-A / Metal-O1 / S1 / S2 / O2 / GLES-B. Fresh local user/cache directory per case. Driver private caches were preserved and warmth is unknown. No driver-cache reset/boot chase or native retry. Earlier locked preflights and CLI ordering rejection are retained; those launched no game. All actual cases ran once and stopped successors on any failed gate.

## Correctness and actual incidence

The diagnostic ON executed 17,271 bytes-only conversions and avoided 3,678,584,832 logical intermediate texture bytes. Original authoritative guest-byte writes remain. OFF incidence was zero. Both raw LCD panel captures at2399/3000, all SDMC/NAND/sysdata persistent bytes, 25 window-level guest ticks/core ticks/PICA command lists/draw requests/top swaps and diagnostic whole Metal work counts matched. All subsequent timing cases passed selected-pixel/files/work gates against their own renderer control. Cross-renderer guest/PICA counters also match: 1,546,454 requested draws and 32,332 command lists each. This is not an every-state or wholeVRAM proof. Cross-renderer captures showed the same scenes and blank lower-panel clear; exact cross-renderer colors are not asserted.

## Warm lab measurements

Refreshes2401–2760, milliseconds per refresh. CPU columns are separate overlapping measurements; do not add them. The frame tails include the existing observation/capture schedule.

| Case | Owner CPU | Process CPU | p99 refresh | Worst refresh |
| --- | ---: | ---: | ---: | ---: |
| gles-a | 12.218 | 13.299 | 21.494 | 23.713 |
| metal-o1 | 14.171 | 16.933 | 21.053 | 26.567 |
| metal-s1 | 14.185 | 16.896 | 21.258 | 27.173 |
| metal-s2 | 14.096 | 16.799 | 18.491 | 28.704 |
| metal-o2 | 14.204 | 16.946 | 20.716 | 27.349 |
| gles-b | 12.305 | 13.388 | 21.755 | 23.475 |

Whole-replay process CPU averaged14.765855 OFF vs14.678919 ON: **0.086936ms / 0.59% lower** in this one bracket. Both ON process-CPU values are below both OFF values; the0.057575ms between-control margin exceeds0.022553ms OFF drift. Owner CPU averaged12.165688 OFF vs12.128191 ON, but its0.005884ms between-control margin is below0.039162ms OFF drift: no convincing owner-thread gain. These are scoped observations, not statistical certainty.

In the warm lab, process CPU averaged16.939461 OFF /16.847896 ON /13.343558 GLES. Owner CPU averaged14.187401 OFF /14.140311 ON /12.261279 GLES. Metal ON still costs about1.879ms more owner CPU and3.504ms more process CPU than GLES. The speed cap hides this headroom gap in average refresh times; neither CPU metric is total SoC/driver-compiler CPU.

The worst warm Metal refresh remained2706:26.567/27.173/28.704/27.349ms in O1/S1/S2/O2. GLES worsts were23.713/23.475ms at2708. One ON worst exceeded both OFF worsts. No claim that tails or all waits improved. Correctness alone is not sufficient for public/default promotion.

## Two distinct hitches

The first diagnostic Metal run stalled13,580.158ms at531 with19 vertex library builds,19 fragment library builds and30 PSOs. Accumulated spans: vertex libraries7,846.958ms, fragment libraries1,681.401ms, PSOs4,492.441ms, translation551.318ms. These can overlap and must not be added. The next diagnostic run still stalled570.461ms: translation519.238ms, vertex2.581ms, fragment0.938ms, PSO4.757ms. The large native-compile reduction follows ordered driver-cache reuse and cannot be credited to the transfer change. Quiet Metal531 remained573.523–593.234ms. First GLES531 was6,167.934ms; final GLES531 was76.876ms. These are observed first/later local-cache-empty runs, not proven driver-cold comparisons.

The tiny late dip is different: diagnostic2706 recorded no runtime shader/library/PSO builds. Warm diagnostic windows counted zero submission-pressure/capacity and upload-arena waits in both policies. They still accumulated about1.64ms/ref in display-transfer host work and0.46ms/ref in native presentation; these are wall spans, may include dependencies and overlap other phases. This does not rule out other dependency/presentation waits and does not justify a queue-capacity change. Around2705, draw commands dominate accumulated GPU command spans (22.798ms OFF /19.896ms ON, versus display0.636/0.580ms). Command spans can overlap or cross refresh boundaries; they are not exclusive vertex/fragment time or proof of the blocking dependency.

Next investigation should separate repeated first-use translation at531 from the exact draw-to-display dependency at2706. Preserve validation/error checks and measure CPU plus frame tails; do not simply move the wait or repeat this completed quartet.

## Retained evidence

[Machine-readable report](m4-fastinterp-linear-transfer-20261210.json) binds source/build/sign/correctness gates, all plans/full gates and retained timing data by SHA256. Private raw artifacts, screenshots, local cartridge and exact repro adapters remain under `/Volumes/Fast/GPT/cara-m1-private-byte-output-20261209/artifacts/m4-linear-transfer-20261210`; copyrighted game assets and signing profiles are not committed. M1 correctness/quiet-admission history is separate; no new M1 timing or performance adoption is claimed.
