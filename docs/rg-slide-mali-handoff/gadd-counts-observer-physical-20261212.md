# RG Slide: genuine seed and physical counts-only observer proof

The private Android observer built from `5521aebeb062a6fd150321f8220fca86486dd184`
now completes the same Gadd save on the physical RG Slide in both clocked and
counts-only modes. This closes a measurement gap. It is **not an optimization,
production frame-time result, or default change**.

The signed APK is `7cc562fc093d7646d7d49d8cf9bbf3b528d6ef5c8953bef9242b95bc45818bf6`.
Its natural engine fingerprint is
`1f38384dbd1bb83f29061b7b801e4d4e8f5a4050e255d260ddd078bf489ed83d`.
Only `org.cara.emu.debug` was replaced. The public application was not changed.

## Genuine seed and retained failures

A normal boot reached File 1, Start and Gadd's “Where to, Luigi?” conversation.
The ordinary save-state menu saved a previously empty slot 1. Checkpoint images
were viewed during navigation and after the save confirmation. No old archive
was loaded, no fingerprint header was changed, and no payload was rewritten.
The final native process was intentionally closed after the save committed;
this seed-acquisition case does not claim a normal native return.

The initial wrapper cases remain failures:

- The first failed before mutation because producer and consumer used different
  macOS monotonic clock APIs. Both now use explicit `CLOCK_MONOTONIC`.
- The second booted but stopped before input because the chosen window dump
  omitted global focus fields. A read-only device query established the real
  global format, followed by a bounded exact-package parser fixture.
- The third reached and saved the intended scene, then failed an offline
  validator that incorrectly compared the header digest with decompressed data.
  That case was never retroactively marked successful.

A separate corrected offline gate matches Core's real format: the header digest
covers **compressed bytes**, declared Zstd frame content size equals archive size,
and decompression returns exactly that size. It passed once in 0.576 seconds.
The genuine archive SHA is
`710fd04b3d7e30fea55f6f3a3bcf2e50c7ea6761805cfa08f3ea1da80c047805`.
It is 28,882,704 bytes compressed including header and has a 165,718,842-byte
uncompressed payload. A separate read-only device proof confirmed the retained
basis state, selected nonstate files and original active configuration/old seed.
The original active root was restored. No extra device rename was needed.

## Two separately released physical cases

`OBS_FINE` ran first, followed only after functional and visual closure by
`OBS_COUNTS`. Both used JIT, fixed 100% guest CPU, native resolution, sound,
frame skip off, retained UBO/state reuse and packed fetch, canonical backing on,
and completion-policy reference off. Both copied and verified the same immutable
seed basis and preserved/restored the original active private root.

Fine enabled renderer/phase/category timing. Counts disabled those phase clocks
while retaining count updates. Raw frame, ROI, pacing and cache clocks remain.
Independent timing diagnostics stayed off. GL checks stayed enabled. Native
restore, stop at refresh 721, actual owner-thread return, remap export and GL
cleanup passed in both; the cached frontend was closed afterward. All owned
collectors, readers and process groups were reaped.

Both selected LCD captures at refreshes 120 and 720 matched byte for byte,
including guest ticks. Visual inspection showed the lit Gadd/Luigi conversation
and the legitimate maroon lower panel. This is a stationary scene proof, not
animated lower-screen, full VRAM or whole-game coverage. Historical capture
metadata labels RGBA while byte order is BGRA; only previews were decoded as
BGRA. Original capture bytes were unchanged. NAND/SDMC/sysdata file comparisons
also matched.

## Work closure and availability

All **66 available legacy/remap fields** matched across all six windows. Counts
exported all **205 integer schema fields**, 52 parts per window, six windows,
and all 36 raw-frame chunks covering 720 refresh samples. Schema transport is
not proof that every possible producer executed. Diagnostic-disabled mailbox
and PostIRQ fields are **unmeasured**, not evidence of zero waits.

The old Fine export lacked full-window `gpu_vertex_draws`, `gpu_vertices`, and
`cpu_vertex_draws`. No values were fabricated for it. Counts positively witnessed
GPU draws and vertices, with zero CPU vertex fallback in every window. Future
Counts-v-Counts controls require the complete **69-field union**, retaining all
legacy lit/fog fields plus these three totals.

The first window observed four LUT uploads and 82,944 bytes, including 59,392
lighting bytes and 1,024 fog bytes. Later zero LUT uploads are interpreted only
after this initialization witness. Each steady 120-refresh window contained
39,960 GPU draws and 26,712,168–26,712,828 GPU vertices. Each also had exactly
360 remaps and 23,592,960 remap bytes: three remaps and 196,608 bytes per refresh.
Independent remap metadata closed all six window totals without overflow.

This enables a current GPU counter capture and a genuinely matched future
completion-policy experiment. It does not establish either one's speed benefit.
No current device-wide GPU counters were collected in this observer pair.

[The published scalar summary](gadd-counts-observer-physical-20261212-summary.json)
records the work and closure gates. Full source/review/clean receipts and raw
artifacts remain local. The publication excludes private nonstate inventories,
ROMs, save payloads, APKs, screenshots and raw user environments.
