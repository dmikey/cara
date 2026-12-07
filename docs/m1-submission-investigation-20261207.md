# M1 submission investigation — 7 December 2026

The corrected passive probe passed its CPU gate and actual normal-boot replay. All 3001 selected guest state/work rows and four selected compositor captures matched retained references. It observed 119352 commits: 46387 byte publication (34786 display,11594 copy,7 fill),39016 draw upload,17391 singleton copy batches,5687 checked depth,5692 pending color,3000 LCD present,2043 decode,136 private mip. There were no ReadGuest copy flushes. Counts identify boundaries, not exclusive CPU/GPU cost or recoverable time.

The copy WAW pairs have disjoint source footprints and overlapping destination footprints. Complementary stripes are plausible but row geometry and failure-prefix semantics are not proven; elision remains on hold.

The first fresh baseline had Metal main-window process CPU21.24–21.30ms/ref versus OpenGL17.92–18.00; both retired over99.5% of instructions on performance cores. Metal kernel CPU was5.04–5.06ms/ref versusGL2.16–2.32. The counters do not identify a specific kernel/driver function.

A private combined-wait adaptive-queue retention change passed44 CPU checks and all six full correctness cases. It did not establish a repeatable CPU win: OFF18.4741/18.6849ms/ref; ON18.4875/17.7289, closest separation negative0.0134ms againstOFFdrift0.2108ms. Both OFF cases already used32slots in the main window. One ON latep99 and lifetimeCPU also regressed beyond the observed OFF range/drift. DefaultOFF, no promotion or repeat. See combined-wait-policy-comparison-attempt-1 for full cases, not only averages. Its lower late shader pause versusGL is separate from steady CPU performance and does not establish cold-driver superiority.

Next isolated test: existing untracked read-only source upload option. Source/lifetime audit covers current native caller, CPUwrites beforecommit, immutable snapshot backing and completed/error-checked arena reuse. All GPU-written resources remain tracked. Four bounded retained reports contain no closed test of this specific option. A reviewed diagnostic-only witness now builds successfully and checks actual tracked2/untracked1 modes for both arena and snapshot families; runtime remains pending. No public app/default changes.

Workload: normal boot3000refreshes,19A presses, intro/title/Gaddlab; not a complete mansion Gate traversal. JIT,guestCPU100%,frameSkipOFF,1x,sound,existing pacing. Four captures are selected checks, not all-frame or wholeVRAM proof. Crossrenderer precision differences are reported; repeated same-renderer captures and retained Metal captures must be exact.

The untracked-upload actual sixcase comparison is now closed: all correctness/mode witnesses PASS; no CPU benefit beyondOFFdrift and ON1 tail/lifetime regressions. KeepOFF, no retry. See untracked-upload-comparison-attempt-1/REPORT.md for all controls. Main trackedMetalCPU18.28–18.38ms/ref versusGL16.07–16.15, while wallnear16.7ms. The remaining2.2ms is CPUheadroom, not evidence of missed guest timing.

# Read-only Metal upload tracking — actual M1 result

7 December 2026. Private source83936b9248ce6c155aabf439d8835d00b292e02a; same binary G1/OpenGL,O1/tracked,U1/untracked,U2/untracked,O2/tracked,G2/OpenGL. JIT4,100%guestCPU,frame skipOFF,1x,sound,existing pacing. Normalboot3000ref intro/title/Gaddlab, not full mansion Gate traversal. Fresh local caches; private drivercache warmth unknown.

**Correctness PASS; performance rejected. Keep existing option OFF.** Both source buffer families actually changed mode2→1, matched=true. All native exits0/reaped/cleanup[], original installed data unchanged. Selected guest state/work/files match. All repeated same-renderer/Metalreference captures exact. Crossrenderer precision differences remain (top MAE0.098–0.303/255,max65; bottom max4 at800, otherwiseexact); this is not pixel-exact GL/Metal parity or all-frame proof.

| Case | Main mean ms | Main p99 ms | Process CPU ms/ref | Late p99 ms | Lifetime CPU s | Native wall s |
|---|---:|---:|---:|---:|---:|---:|
| G1 | 16.608 | 17.734 | 16.148 | 55.392 | 49.683 | 60.943 |
| O1 | 16.661 | 17.128 | 18.283 | 17.652 | 50.899 | 54.919 |
| U1 | 17.141 | 23.646 | 18.600 | 20.073 | 52.751 | 54.910 |
| U2 | 16.665 | 17.102 | 18.340 | 18.270 | 50.832 | 54.568 |
| O2 | 16.732 | 18.031 | 18.383 | 18.051 | 51.066 | 54.800 |
| G2 | 16.606 | 17.550 | 16.075 | 55.655 | 48.912 | 59.528 |

BothON CPU did not beat bothOFF: closest separation -0.3171ms/ref againstOFFdrift0.1002. U1 also worsened mainp99,latep99,andlifetimeCPU beyondOFFdrift. U2alone does not establish a win. No thresholds/queue sizes/cache reset/retries. Combinedwait policy0 throughout.

TrackedMetalmainwall16.661–16.732ms versusOpenGL16.606–16.608ms. MainCPU18.283–18.383 versus16.075–16.148ms/ref: about2.2ms extraCPU remains despite nearcap pacing. Do not addCPU andwall, or callCPUdelta GPU time. Metal late shaderpause advantage is separate from stablemainCPU.

Corrected census identifies16844draw→Display commit pairs, but current ownership contracts and original error-prefix require a sealed private composite to remove a command. The census lacks actual Display source/dest/attachment ranges; no eligible incidence or safe direct batching proven. See ../display-submit-next-source-audit-v1/REPORT.md. No safe simple submission cut is ready; do not revive zero-incidence ReadGuest or closed buffer pools.

Raw REPORT.json and PERFORMANCE-ANALYSIS.json retain all six cases and main/late/whole stats. Public apps/defaults/main untouched.
