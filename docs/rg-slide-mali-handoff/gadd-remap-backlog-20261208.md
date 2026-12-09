# Gadd remap and blit backlog: physical work differs across controls

## Conditions and closure

Physical RG Slide, Unisoc T820 / Mali-G57. Private `org.cara.emu.debug` only; JIT, fixed guest CPU 100%, 1×, sound, Performance Mode, Adaptive Frame Skip OFF. UBO/layout/state/packed-fetch reuse and prior private color-retention/idle-window paths ON. Rejected RGB8 copy-image OFF. R5 completion reference ON, R6 OFF; each once, R6 only after R5 full PASS. This is diagnostic attribution, not a quiet timing retry or a new adoption test.

Corrected observer source `b0f31c860fd3773be090d3a0ea1db460e2c1765e`, [both Android builds PASS](https://github.com/dmikey/cara/actions/runs/48181202090). Installed native SHA `84873a6d00c6baa6e94bf65a6b37662762bb0d0253bb22815a3a487e7e3443f9`; exact symbols/ELF IDs joined. The first JNI-only observer build passed compilation but failed its literal activation gate because the direct-mode hook was compiled out; it never ran. Failure receipt preserved.

The changed core fingerprint required a genuine new normal-boot Gadd archive, FP `449f6d5fc0094c2621ae1bf30a417f2463e2fedb48e930215e5493899799ba78`, archive SHA `47960491b044d5034b87f327d95b3ff2c52df50202ffe595d000cfd0ff20acb9`. Header/digest/backend checked, no foreign state or header bypass. No comparison of diagnostic timings to the previous-source quiet quartet.

R5/R6 each completed 721 refreshes, native returned, GL errors 0, observers reaped, owned package closed. Raw both-LCD bytes, metadata and ticks at120/720, guest file digests and existing non-timing draw/upload/LUT/index/work vectors match exactly. Visual review shows the Gadd conversation above and the expected maroon lower panel. Screenshots are outside each 8-second process-wide CPU/scheduler/GPU profile. Six detailed windows are available; these are not complete 600-refresh raw quiet quantiles.

## New physical-work mismatch

Steady windows241–721 cover600 refreshes:

| Remap source → destination | R5 ON calls/ref; bytes/ref | R6 OFF calls/ref; bytes/ref |
| --- | ---: | ---: |
| Tiled32bpp → linear32bpp; last writer DrawColor, VS entry159 |3;196,608|3;196,608|
| Linear32bpp → linear32bpp; last writer TextureCopy |0;0|2;424,960|

Every recorder window reconciles to independent remap call/byte counters, overflow0. Last-writer coverage includes the sampled spans; it is not complete writer history. VS entry159 is not a unique shader-source identity. Aggregate bytes do not prove each call has the same size.

**Equal selected output and guest work did not imply equal host copy work.** The extra two remaps are not yet proved redundant or caused by the completion-policy option. They could reflect earlier surface/view selection. This also limits interpreting the previous CPU difference as an isolated lookup saving; it remains an observed bracket difference and a failed end-to-end adoption.

Source inspection finds a concrete possible instability: `SurfaceSet` uses the default `std::set<shared_ptr<CachedSurface>>` shared-ownership ordering (`owner_before`). `FindMatch` ranks resolution scale, validity and copyable interval length, then keeps the first tied candidate. `TryRemapSurface` similarly takes the first valid source rectangle. Neither ordering is a stable logical layout identity across processes. This establishes a potential mechanism, **not which choice caused these remaps**. `CanCopy` already precedes remapping and requires a compatible subrectangle or fill, including tiling, stride and addressing checks. Merely seeing linear32bpp on both sides does not justify replacing the remap with a blit.

## The wait lands mainly at blits and clears

Complete sampled owner off-core intervals during each 8-second profile:

| Context | R5 ON ms | R6 OFF ms |
| --- | ---: | ---: |
| All owner off-core |1,565.238|1,696.344|
| BlitTextures / framebuffer blit |1,272.728|762.038|
| CopySurface |124.039|706.116|
| DrawScreens |50.151|196.571|
| Byte-remap checked draw |0.503|0.533|

Most R6 CopySurface off-core time is under `glClearBufferfv` (703.362ms). These are sampled blocking/runnable intervals, not exclusive GPU execution. Waiting can move between API boundaries. They do not show that deleting a small remap's CPU span recovers the dominant backlog.

## All-thread CPU was necessary

The Mali command backend accounts for18.06% /19.79% of captured app CPU, with98.14% /98.32% of its CPU samples on cores0–3. NativeEmulation accounts for72.01% /69.49%, mostly on CPU7. Core capacities read as336 for0–3,869 for4–6,1024 for7. This is sampled placement, not a proven affinity bottleneck.

A one-time read-only R6 task snapshot **after** recording ended found backend nice−10 (already elevated), owner nice0, all SCHED_OTHER. Do not infer priority from CPU placement or blindly increase it. No affinity, scheduler, frequency or system-service changes were made. The extra post-profile read must not be treated as an identical observer for subsequent tails outside the recorded interval.

Devicewide counters show about850.6M active cycles per wall second; core-active/(4×GPU-active) about95%. Fragment-queue issue waits and tiler-position waits are substantial. These overlapping devicewide metrics include compositor and stalled work. They do not establish actual clock frequency, wall utilization, exclusive vertex/fragment time or saturated memory bandwidth. The fixed-duration profiles progress through different amounts of guest work.

## Decision and next discriminator

Completion reference remains default OFF: prior quiet wall mean29.87ms OFF versus31.63ms ON, with worse ON tails. **16.7ms is not reached.** No remap, blit, validity, ownership or error check was removed. All replay/diagnostic options are restored OFF in the owned app; earlier private color/idle paths stay ON for continuation. Public apps/defaults untouched.

The next bounded trace must join the earliest divergent acquisition to stable creation identities, full layouts/addresses/strides, exact CanCopy rejection predicates, valid intervals and writer provenance. Capture tied candidates as well as the winner. It must have fixed storage bounds, overflow rejection and count/byte reconciliation before any selection change is tried. This is preferable to guessing that linear remaps can be skipped or treating backend placement as the cause. [Source-reviewed next question, not a runtime release](evidence/gadd-20261208/remap-allthread/NEXT-PROVENANCE-PLAN.json).

[Measurements and source-bound evidence](evidence/gadd-20261208/remap-allthread/FINDINGS.json) · [Evidence manifest, including hashes of locally retained large traces](evidence/gadd-20261208/remap-allthread/MANIFEST.json).

## Follow-up: shifted views identified

[The bounded layout trace](gadd-shifted-view-cycle-20261208.md) reproduced the three-versus-five path and joined it to the same two equal-ranked linear views, offset by 32 bytes. Choosing the shifted view adds two 212,480-byte remaps per refresh. This is now an observed host alias cycle, rather than only a selection hypothesis. A default-off canonical tie fix is staged; physical-device correctness and quiet timing gates remain required.
