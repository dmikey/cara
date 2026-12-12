# Canonical Gadd CPU and wait attribution, December 11, 2026

The fresh RG Slide trace removes the earlier three-versus-five-remap ambiguity. It still finds substantial CPU work and blocking at framebuffer copies. **No new renderer speedup or 16.7ms result is established.** The previous stable-subrectangle quiet trial remains closed OFF; it was not repeated.

## Physical workload and proof

The existing verified private binary at `328f12fc` loaded its genuine matching Gadd slot1 on the physical Unisoc T820 / Mali-G57. JIT, fixed guest CPU100%,1x,sound,Performance Mode and Adaptive Frame Skip OFF were retained, with accepted UBO/layout/state/packed fetch and earlier private color/idle settings. Canonical backing was selected only to make the actual physical work deterministic for attribution; this is not default adoption.

CP2 completed721refreshes. The native thread returned, noGL cleanup/context errors were accepted, all owned host groups reaped,57proper-host quiet checks passed, and the private original active tree/config was restored. Both LCD raw bytes, metadata and guest ticks at120/720, guest files, and every logged non-timing staging/LUT/index/work/reuse/draw vector exactly match retained same-binaryR12. Both previews were opened: upper lit Gadd/Luigi conversation and legitimate maroon lower panel. This is selected parity, not animated lower-screen, allCPU/VRAM or whole-game proof.

Independent metadata and window totals reconcile exactly with zero overflow:1,800remaps and117,964,800bytes over600steadyrefreshes,3remaps and196,608B/ref. No differing five-remap control is subtracted from this observation.

## Current costs

The all-thread cpu-clock199Hz plus scheduler recording began after241 and ran about8seconds. Its entire sample interval, with0.5second conservative margins, lies after capture120 and before720. Overlapping windows361/481/601 report zero known shader builds. Raw/text1829CPU samples reconcile, with zero lost samples. Exact recorded ELF build ID and sized native symbols were verified. Restricted kernel addresses and stripped Mali internal symbols remain unresolved; no security controls were changed.

| Observation | Result | Meaning |
| --- | ---: | --- |
| NativeEmulation CPU samples |1,364 /74.58% of captured app CPU|Sampled app-thread work, not utilization of all CPUs|
| Mali command backend CPU samples |319 /17.44%|Additional app-side driver work; not GPU execution|
| Owner self library samples |Cara32.26%, Mali29.25%,libc18.55%,unknown15.76%|Unknown remains unknown; sample shares, not phase durations|
| Owner memcpy / memcmp / memset self samples |4.25% /5.87% /3.30%|Current materialization/comparison opportunity; not all removable|
| First native packed preparation / upload-order lookup |5.13% /4.47%|Includes callees; overlaps other categories|
| Inclusive DrawElements / DrawArrays |7.04% /7.04%|Driver draw contexts overlap native parents|
| Complete sampled owner off-core intervals |1,253,total1,167.407ms,max14.637ms|Blocked or runnable/descheduled; not GPU duration|
| First native BlitTextures off-core |1,028.599ms,88.11% of sampled off-core|Where inherited work or scheduling delay becomes visible|

Inclusive blit callers identify display transfer at606.259ms across482complete intervals, and texture copy at450.266ms across326. These inclusive caller buckets must not be added to the first-native category above. The checked byte-remap draw accounts for only about2.25ms of sampled off-core intervals. Nine open edge intervals are excluded; unmatched joins are empty.

The five compile-free120-refresh windows report graphics-command owner CPU **16.30ms/ref** and guest execution about **5.82ms/ref**, with other exclusive CPU categories also present. Nested upload/submit/state spans cannot be added to those exclusive categories. These are instrumented diagnostics, not a matched performance result. Eliminating only off-core waits cannot by itself close the full-frame budget.

## Which CPU copies belong to Cara?

The retained owner stacks distinguish the caller of each libc self sample. This identifies the calling code, not memory ownership or a promised time saving.

| Self-sampled operation | Samples | Cara caller | Mali-internal caller | Main Cara caller |
| --- | ---: | ---: | ---: | --- |
| memcmp |80|78|2|58 upload-order comparisons;13 guest index-cache comparisons|
| memcpy |58|53|5|45 packed-vertex preparation|
| memset |45|30|15|19 packed preparation;10 vector append/initialization|
| Emulated TLS / pthread key lookup |35 /30|35 /30|0 /0|51 of the65 samples lead to WritePicaReg or the completion-policy TLS wrapper|

These are disjoint self-sample counts within each operation, with1364 owner CPU samples as the common denominator. They cannot be added to inclusive GL/native-parent percentages or converted into milliseconds saved. Most comparison and copy samples belong to Cara, so the driver is not the only CPU opportunity. Required current-byte validation cannot simply be omitted, and closed snapshot/pool/zero-tail experiments remain closed.

The TLS breakdown also limits the instrumentation explanation: only five of the65 TLS/key samples lead directly to FrameTiming::Scope. The dominant completion-policy caller is shared with the new M1 profile. The existing `CARA_PICA_COMPLETION_POLICY_REFERENCE` option already resolves the same TLS object once per command list after BeginPicaCommandList and reads its live render flag at both original scalar accounting points. No duplicate implementation or repeat of its104-case component test was made. It is OFF here. Its old Mali timing trial failed end-to-end gates and was later confounded by differing physical remap work; no isolated saving or default activation is claimed. A future newly reviewed comparison must hold canonical backing and actual remap work equal, rather than repeat that old recipe. The TLS initialization wrapper appearing on stacks does not imply the environment-based initializer repeatedly runs.

[Exact libc/TLS caller partition](evidence/gadd-20261211/CP2/LIBC-TLS-CALLER-ATTRIBUTION.json). The sampled disabled-scope constructor also reads the TLS counters before its explicit enabled argument; reversing those pure boolean operands is an unimplemented source lead, with no production benefit established from this fine-instrumented profile.

## Source review and next isolated question

Exact native stacks lead from `AccelerateDisplayTransfer` or `AccelerateTextureCopy`, through `BlitSurfaces`, into `glBlitFramebuffer`. Current copies stay on the GPU; no CPU download is observed in these window counters. Display transfers can reverse orientation for tiled/linear layouts, explicitly flip, scale or convert formats. The existing GLES image-copy trial requires exact format/extent/orientation/disjointness and its earlier quiet trial failed full acceptance. It is not retried or silently enabled. Ordinary draw FBO pools, snapshot leases, unchecked blits and completion-policy lookup experiments also remain closed.

The stacks identify a boundary where waiting occurs, not the precise preceding GPU writer or a redundant copy. No safe eliminated boundary is proven yet. The next source-only plan extends the existing bounded copy identity trace to display transfers, which currently lack `TextureCopyTrace::current`, and binds actual formats, rectangles, scale, alias/lifetime, original writer and first consumer. It must retain every existing copy, error, ownership and guest timing rule, add no forced GPU waits, reject overflow, and reconcile calls/bytes before selecting a distinct change. Any fix needs separate matched correctness and quiet tail gates. [Exact next plan](evidence/gadd-20261211/NEXT-DEPENDENCY-PLAN.json).

## Preserved failures and harness repair

CP1 stopped after121before the profiler, with `BlockingIOError(35)` from a quiet check; its cause is not retrospectively proved. Cleanup closed only the owned debug app and restored the original private tree/config. No timing or screenshot parity claim usesCP1. A first CPU fixture was blocked by sandbox sysctl admission and preserved; proper-host fixtures then demonstrated that two identical transient exclusive gameplay probes can conflict. Serializing task monitors through a separate0600mutex makes those probes pass, while an actual held gameplay lock still fails immediately and mutex timeout fails closed. The shared original monitor is unchanged. CP2 was a separately reviewed explicit release, not an automatic retry.

A post-exit correctness reader first looked for raw screenshots in the tracked documentation archive. It was corrected to the original retained output directory only after its receipt/log/layout hashes matched the tracked evidence. No native replay or relaxed parity followed.

[Machine-readable findings](evidence/gadd-20261211/ACTUAL-REPORT.json) · [CPU/scheduler details](evidence/gadd-20261211/CP2/APP-THREAD-PROFILE-GATE.json) · [Both-LCD/work gate](evidence/gadd-20261211/CP2/CORRECTNESS-GATE.json) · [Frozen harness and evidence](evidence/gadd-20261211/README.md).

The [follow-up feasibility review](gadd-completion-policy-canonical-plan-20261211.md) confirms that a canonical-backed policy0/1 comparison would be distinct, but existing frames-only arms cannot export every required work vector without fine timing. No quiet quartet is released until a separate counts-only observer, matching binary and genuine seed are validated.
