# M1 fragment translation cache: correct output, activation rejected

The fragment cache passed correctness but failed the predeclared performance gate.
Keep upload packing and the previously validated 24-contract cache enabled in the
private profile. Keep `CARA_METAL_REUSE_FRAGMENT_TRANSLATION=0`. Public defaults,
installed apps and their data are unchanged. This is a closed experiment, not a
claim that Metal beats OpenGL.

## Implementation and independent verification

Measured source: `79a1029567eb4f86585c1c38285d2a409016cf78`.
The new per-translator-thread cache owns complete fragment MSL, all resource binding
metadata and the typed input interface. Its key includes the complete prepared
fragment source and the selected vertex mode/raw/constants contract. Hits recheck
input/output compatibility and attach the current selected vertex MSL. Admission
follows the original successful parse, link, mapIO, SPIR-V and binding checks. The
limits are 64 entries, 4 MiB source-plus-MSL payload and 256 KiB per entry; metadata
and allocator overhead are outside those payload limits. This is not a hard RSS cap.
It does not skip Metal library/PSO creation or alter shaders, guest timing or draws.

A same-binary OFF/ON correctness pair independently regenerated the complete
vertex and fragment MSL and binding metadata for all 89 reused linked results in
each arm: 89 checked, zero failures. The full-pair oracle bypasses the caches.
At refresh 2857, the new cache actually hit six times. Both arms had 3,114,508
current read ranges, 21,441,703,910 read bytes, 43,435 input uploads and 94,568,960
payload bytes. All 3001 guest state/work ledger rows, persistent guest bytes and
selected upper/lower LCD captures matched within each renderer. Packing actually
appended beside in-flight readers; ownership, completion and error checks remained.

The original first control stopped at refresh 2353 and failed its required task
counter window. Its receipt remains preserved; the external stop cause was not
established. The user's explicit continuation authorized one resumed complete pair.
No incomplete result was accepted and no completion gate was weakened.

## One quiet comparison, with no automatic retries

Sequence: G1 OpenGL, O1 Metal fragment cache OFF, S1 ON, S2 ON, O2 OFF, G2 OpenGL.
Packing and the 24-contract cache stayed ON throughout Metal. JIT, fixed guest CLK
100%, all four timers, SDL sound, 1x, 100% pacing and frame skip OFF were unchanged.
Each case used a fresh private local shader cache; driver private-cache warmth is
unknown. Oracle and fine profiling were OFF during timing. The workload normally
booted for 3000 refreshes with nineteen A presses: title, intro and Gadd lab, not
a full mansion Gate traversal. Selected both-screen captures were at 800, 1600,
2400 and 3000. All six processes exited zero, reaped unforced with empty owned
groups; required work, state and within-renderer pixels passed. Existing OpenGL
versus Metal color differences remain, so this is not exact cross-renderer parity.

| Case | Refresh 2857 elapsed ms | Owner CPU ms | Process CPU ms |
| --- | ---: | ---: | ---: |
| G1 OpenGL | 1162.040 | 17.649 | 956.129 |
| O1 OFF | 222.003 | 211.488 | 227.551 |
| S1 ON | 146.066 | 138.331 | 152.264 |
| S2 ON | 121.448 | 117.318 | 125.689 |
| O2 OFF | 170.893 | 164.153 | 176.194 |
| G2 OpenGL | 953.226 | 15.939 | 922.669 |

The closest elapsed improvement was 24.828 ms, below the OFF drift of 51.110 ms.
Owner and process CPU also failed the beyond-control-drift rule. Smaller observed
hitches are therefore not a verified performance win.

Warm refreshes 2401-2800 used 26.597/26.648 ms process CPU per refresh with the new
cache, against 23.629/24.877 OFF and 21.183/23.347 OpenGL. Mean and tail guards also
failed. Retained queue-policy samples averaged 3.370 ms submission wait in S2,
against 0/0.102 ms OFF; S1 was 0.103 ms. Sample coverage differs (240 versus 360
samples in one window), so these averages are not extrapolated or subtracted as
matched per-refresh totals. Upload-arena waits were zero in those samples. This
fails the requirement not to shift cost into another wait.

## Fine diagnostic and remaining cost

A separate first post-fix diagnostic passed the same work/state/pixel checks.
At 2857, fragment parse/SPIR-V/MSL counts fell from 17 to 11, with six cache hits.
Measured host translation scope fell from 128.625 to 97.235 ms. Remaining fragment
parse was 22.399 ms, fragment SPIR-V 6.419 ms and fragment MSL generation 26.202 ms;
vertex parse was 14.062 ms and vertex MSL 14.802 ms. Ten fragment library calls
cost 2.601 ms. These are overlapping diagnostic host elapsed scopes, not physical
GPU time, not additive and not the quiet comparison. There were no translation
calls in either diagnostic's pre-hitch warm interval (2401-2856). Translation
reuse cannot explain away the warm slowdown.

Retained task counters show S1 retired slightly fewer instructions than OFF yet
used more cycles/CPU; S2 retired more instructions as well. These counters do not
isolate external scheduling, cache behavior or GPU utilization. No scheduler or
GPU-saturation conclusion is inferred from them.

## Reproduction and disposition

Local evidence: `outputs/cara-m1-fragment-translation-20261209/FINAL-GATE.json`,
`FRAGMENT-CORRECTNESS-GATE.json`, the single `fragment-comparison-attempt-1`
report/analyses, and `postfix-profile-attempt-1/DETAILED-PHASES.json`. Exact local
runner scripts and hashes are retained under `repro/`. They require their reviewed
local helpers, installed-app manifests and authentic console configuration; they
are not portable standalone test commands. Preserve the failed first control.

Exact tested products are frozen at
`/Volumes/Fast/GPT/cara-m1-private-byte-output-20261209/frozen-m1-fragment-79a10295`
with binary hashes and the build audit. Later documentation/profile-selector edits
do not represent another measured binary. The explicit private selector remains
OFF, while accepted packing/cache24 remain ON. No quiet rerun, install or public
promotion followed this failed gate. Further work should isolate remaining miss
translation or warm draw/queue cost as a distinct reviewed experiment.
