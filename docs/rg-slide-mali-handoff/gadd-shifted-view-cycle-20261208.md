# Gadd: why one process does five remaps instead of three

## Reproduced and joined to the exact views

Private physical RG Slide / T820 / Mali-G57, JIT100%,1×,sound, Performance Mode, Adaptive Frame Skip OFF. New bounded observer source31d1dceb, [both Android builds PASS](https://github.com/dmikey/cara/actions/runs/48186871936). Actual ELF/markers/engine checked. New genuine normal-boot Gadd archive FPab8a75c3..., SHA9b6b2acd8bac26fe2159e9a073e0cf97d872224e73d1b2a9374cfb1d1146de6d, backend2, sizes/digest verified. Earlier archives/roots preserved. This observer adds default-OFF metadata only; it does not choose a different surface.

R9 original completion lookup OFF and R10 lookup ON each ran once, to721, no external CPU/GPU profiler. Both native returned, GL0, owned processes closed; recorder overflow0 and every whole-process remap call/byte reconciles to independent six-window counters. Both raw LCD captures, metadata/ticks at120/720, guest file digests and all logged required draw/upload/LUT/index/work vectors match exactly. These are instrumented diagnostics, not quiet speed measurements.

| Repeated linear view | Guest interval | Width × height / stride | Bytes |
| --- | --- | --- | ---: |
| Creation6, canonical |0x18000000–0x18034000|128×416 /128|212,992|
| Creation5, shifted |0x18000020–0x18034020|128×416 /128|212,992|

The common texture subrectangle starts at0x18000020, width120,height416,stride128, ends0x18034000. Both views satisfy the existing subrectangle predicate, equal scale1, invalidity and full-interval-length rank. `FindMatch<SubRect|Invalid>` keeps the first encountered shared-ownership-ordered candidate. R9 keeps creation6; R10 keeps creation5. The single tied pair is observed1,440 times, frames1–720, with reverse current/challenger order across the processes. Numeric creation/GL IDs only join within a process; full logical layouts identify the corresponding views across processes.

The canonical choice uses three real tiled-to-linear remaps from the framebuffer:196,096B +32B +480B =196,608B/ref. The shifted choice still performs that required conversion work, distributed between the two views, and adds two **212,480B** linear remaps per refresh, one in each direction. The shifted starts force a subrectangle to cross a source row boundary (`CanSubRect` right exceeds source stride), so the existing code correctly rejects a single rectangular blit. Simply replacing those two remaps with a blit would be wrong. The opportunity is choosing one consistent backing view earlier.

| Steady physical work | R9 | R10 |
| --- | ---: | ---: |
| Remap calls/ref |3|5|
| Remapped bytes/ref |196,608|621,568|
| Extra shifted-view copies |0|424,960B/ref|

This reproduces the earlier3vs5 discrepancy with the **opposite completion-policy association** from R5/R6. It invalidates a simple policy-causes-remaps interpretation. The lower-owner-CPU lookup bracket remains a failed adoption, not a proved isolated saving. Diagnostic struct size and allocation changes can affect the ordering; do not compare timings across sources/seeds.

## Isolated fix: actual correctness and timing now complete

Source328f12fc adds an immutable default-OFF `CARA_SURFACE_STABLE_SUBRECT_TIES` (private Android key `surface_stable_subrect_ties`). Only after all existing SubRect|Invalid eligibility and scale/validity/coverage ranks tie, a logical-layout tuple chooses a deterministic backing view. No game hash, address or shader is hardcoded. Copy/Exact/Expand/TexCopy ranking and later validation, byte ownership, errors, guest timing, all draws/effects and the three required conversions remain intact.

The actual shared comparison helper passed the retained aligned/shifted layouts in both iteration orders, reversal and identity checks. This is CPU comparison behavior, not driver/game proof. That prospective design required both builds, a new matching genuine seed, original/canonical correctness at four selected LCD frames with completion reference OFF in both, then one conditional quiet quartet. Those gates are now completed below; no repeat/boot chase or zero-to-zero gain claim.

## Preserved reader issues

The first offline ELF audit expected global T/W symbols; the actual fingerprint getter is local text `t`. The corrected reader still requires the exact name/address, actual disassembly and unique allocated literal section. No binary change/rebuild/native retry.

The first local R9 preview interpreted `.rgba` literally. The existing proof writer uses `FlipPixels`, which swaps red/blue as well as rows, so these retained bytes are top-down BGRA despite the inaccurate RGBA metadata label. Render previews accordingly; raw byte/metadata parity checks remain unchanged. The live game colors match the corrected preview. This diagnostic label defect is recorded separately; frozen runtime was not changed between cases.

[Pair gate](evidence/gadd-20261208/remap-layout/REMAP-LAYOUT-PAIR-GATE.json) · [Full logical layouts and tie counts](evidence/gadd-20261208/remap-layout/R10/remap-layout.json) · [Source review and next gates](evidence/gadd-20261208/remap-layout/STABLE-SUBRECT-PLAN.json).

## Candidate replay: the copy cycle is avoided safely

Source `328f12fcc4cb620367ac66002309a0b3396e3ddb`, [both Android builds PASS](https://github.com/dmikey/cara/actions/runs/48190128962). Exact stripped native SHA `a051a46a4b4bc9f8b6d2ffcfdee2aee43d34f780633d66f271436222e5b4120b`; matching ELF build ID and actual owner0/1 markers checked. Its new genuine normal-boot Gadd archive has FP `bf77c21ae36197674f82845ca56dc22e3a9ba7e116643cf7b3c9e15659648b87`, SHA `7e3392003ee4facd8a3712e921c8b00f71cf7f7126dccd5038f580434cb17e3e`; no foreign state or header edit.

R11 original and R12 canonical each ran once with completion lookup OFF in both. Both LCD raw bytes, metadata and guest ticks at120/240/480/720, guest files and every logged required draw/upload/LUT/index/work vector match exactly. Native returned, GL0, cleanup PASS, recorder overflow0, remap calls/bytes independently reconciled. The source-format/ownership checks remain in force. Selected captures are not whole-VRAM or all guest CPU-state proof.

Over the600 steady diagnostic refreshes, R11 has3,000 remaps /372,940,800B and R12 has1,800 /117,964,800B. This is a real reduction from5 to3 remaps/ref and621,568 to196,608B/ref, while retaining the three required tiled conversions. The exact matched replay proves the shifted-view cycle can be avoided without changing selected output or required guest work. It does not by itself establish a quiet speedup.

## One quiet quartet, closed: no adoption

New case names preserve the older T1/U1 experiments. Each case has600 complete scored raw refreshes121–720,36 transport chunks, two ROI owner CPU/wall reads, and full native/cleanup gates. No screenshots, detailed renderer/category clocks, layout census or external profilers. Same binary, immutable seed/cache, settings and no guest input. Each next case followed only the previous full PASS; each ran once.

| Case | Canonical tie | Owner CPU ms/ref | Wall ms/ref | p50 ms | p99 ms | Worst ms / refresh |
| --- | --- | ---: | ---: | ---: | ---: | --- |
| CSO1 |OFF|24.343087|29.782569|29.729193|35.696423|39.684461 /411|
| CSN1 |ON|24.489309|29.667227|29.719366|34.141308|35.306116 /545|
| CSN2 |ON|23.811485|29.838394|29.737481|35.945693|39.049423 /411|
| CSO2 |OFF|23.690978|29.952245|29.787789|35.459538|39.273154 /411|

Mean wall29.867407→29.752811ms: about0.114596ms (0.384%) lower, smaller than the0.169675ms OFF drift. Mean owner CPU24.017033→24.150397ms is0.133364ms higher; OFF drift0.652109ms. ON p99/worst improvements are inconsistent under the predeclared beyond-drift gates. Native launch-to-stop and lifetime-process CPU guards pass; owner CPU, ROI wall, p99 and worst adoption guards fail. The quiet OFF processes have no layout census, so their exact tied-view choices are unknown; do not claim both quiet controls executed five remaps.

**No convincing end-to-end speedup is established. 16.7ms is not reached.** Leave the candidate default OFF; preserve the verified opt-in fix and do not repeat/relax this quartet. All private replay/diagnostic settings are restored OFF; earlier private color-retention/idle paths remain ON, JIT100%, frame skip OFF. Public apps and defaults untouched.

The retained fixed diagnostic still has a9.63ms submission wall span at refresh464 (shader compile0), and a4.685ms presentation-compose span at397. These are overlapping instrumented host spans, not exclusive GPU time or direct explanations of quiet refresh411. They point the next investigation toward normal draw/presentation backlog, rather than treating the removed alias cycle as the entire slowdown.

[Actual copy-avoidance and parity gate](evidence/gadd-20261208/stable-subrect/STABLE-SUBRECT-PAIR-GATE.json) · [Predeclared quiet verdict](evidence/gadd-20261208/stable-subrect/STABLE-SUBRECT-TIMING-DECISION.json) · [Restored owned configuration](evidence/gadd-20261208/stable-subrect/STABLE-SUBRECT-PRIVATE-CLOSURE.json) · [Remaining backlog evidence](evidence/gadd-20261208/stable-subrect/NEXT-BACKLOG.json).

The setup closure checker initially expected only a `released` lease result; the actual bounded lease correctly noticed the deliberately closed setup PID was gone. PID/birth/collector receipts and actual PID absence were checked; no candidate native case had started. Quiet preflight separately caught already-used case names before release; all previous artifacts were preserved and new names were frozen in a separate manifest. Neither preflight failure caused a native retry or changed the binary/seed/workload.

## Mainline integration

The clean integration is based on main567ab736. It carries the exact tested comparison helper, the same FindMatch decision body, and the default-off Android configuration/owner marker. Source comparison confirms the only removed statement inside FindMatch is the optional RemapLayoutTrace metadata callback. It does not carry the diagnostic recorder, creation-ID field, completion-policy optimization, other rejected runtime experiments, or investigation signing/build changes. The archived device measurements still refer to their exact research binaries and fingerprints; they are not new physical measurements of the mainline integration build. Build validation is required on the PR. The existing renderer-context destruction fix is already on main and remains intact.
