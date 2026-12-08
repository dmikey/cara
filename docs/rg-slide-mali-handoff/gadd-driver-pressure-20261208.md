# Slide Gadd: driver work and GPU issue pressure, December 8

## Physical result

Main f95a0205 still takes roughly33.9ms per refresh in the stationary “Where to, Luigi?” lab at JIT, fixed guestCLK100%,1×, sound on and Adaptive Frame Skip OFF. Preliminary graphics-command owner CPU is21.49ms/ref and guest execution5.71ms/ref. Nested phase timings must not be added. No16.7ms result is established.

The new bounded D2 replay loaded a genuine matching state, ran721refreshes and returned normally. It retained four native both-LCD captures. All four images were opened; lit Gadd/Luigi and the lower maroon panel are present. Current native readback swaps R/B despite the historical RGBA metadata; visual decoding uses BGRA and parity uses unchanged raw bytes. Exact source930f307c sized ELF functions, APK .text and build ID were joined to1474 CPU samples, zero lost. Inclusive DrawElements9.29%, DrawArrays6.85%, FramebufferTexture2D6.31%; memcmp5.02% and memcpy4.27% self. These are sampled CPU contexts, not GPU duration or additive exclusive API costs.

There are350draws and42color attachment API calls per refresh in the warm scored windows. Of93 sampled framebuffer-driver callchains,68 return into ordinary Draw and13 into BindFramebufferColor via CopySurface/FillSurface. This warrants studying target transitions; it does not establish that42calls can be removed.

D2 hardware intervals show ALU19.42%, fragment-issue wait59.50% and position-shading wait41.80% of the sampler's GPU-active denominator, with core-active93.27%. External traffic reads1118.81MB/s and writes1263.12MB/s; read/write bus-stall ratios5.90%/13.56%. These overlap, include stalled/pending work and other device consumers, and are not current frequency or wall-busy percentages. They do not establish memory-bus saturation. The device denied live devfreq reads. High activity with lower arithmetic utilization is a reason to distinguish issue/dependency pressure from useful shader execution, not proof of a particular fix.

## One isolated fixed-FBO candidate

Sourcead79aab7, run47996420716, both Android backends PASS. Atlas APK3eef949603c845dc58c7e88d99ddd5fca599b875def2aca40343b46d350b81ca; native17bee5beb2bedaa0362d8c03c5a0ce5d4fb6cec201265ff39055e6a14a95db6e. Installed only as task-owned org.cara.emu.debug, locally signed. Public and two old private apps were preserved.

New enginebd7be8977ece6360799684c96f3da2ebcfdf066b6f0f01df4b158734f2af121e required a genuine normal-boot Gadd state, dd6367f76b57faf8bf2b0f9f793fb587ffa95277234b0dfdfedcf06a6c465bd5. It was saved through ordinary UI, validated by header, backend2, compressed-payload SHA and decompression size. No state header override. Each case cloned the same immutable state, learned cache and guest files.

C0OFF and C1ON each passed721refreshes, native-thread return and cleanup. Four raw both-LCD images and metadata, guest ticks, logged staging/LUT/work/reuse/topology counts, draw counts and NAND/SDMC/sysdata digests matched exactly. Zero callback ERROR/UNDEFINED_BEHAVIOR messages. Scored ON acquired the helper13times/ref:6attachments and7hits. This is selected replay correctness, not whole-game or whole-VRAM proof.

| Instrumented span/count per refresh | C0 OFF | C1 ON |
| --- | ---: | ---: |
| Color attachment calls |42|43|
| Attachment elapsed, ms |3.042|4.118|
| StateApply elapsed, ms |4.521|2.023|
| Draw elapsed, ms |17.372|20.400|
| Submission elapsed, ms |4.998|5.566|
| Graphics-command owner CPU, ms |21.217|20.665|

These are ordered, instrumented correctness arms. They cannot prove a quiet gain; elapsed spans overlap other work. Lower StateApply time coexists with higher draw and attachment time. Extra framebuffer switching can therefore expose cost elsewhere even with exact output. The fixed-FBO route stays OFF. It is distinct from the closed8-entry paired draw FBO cache and whole-fill expansion experiments; neither was repeated.

## Timing failure and stop

Only O1OFF ran. Its native lifecycle passed, but Android truncated every raw120-frame sample message to1058characters including the log prefix: only76–81 sample entries survived. The source valid=1 flag covered its local snprintf buffer, not Android transport. A valid p50/p99 for the complete600-refresh ROI cannot be reconstructed from this partial export. O1 is INVALID for the proposed adoption gate. S1/S2/O2 were NOT RUN; no automatic retry, no ON quiet timing and no benefit claim. The host runner now requires each preceding complete gate, so process exit alone cannot unlock the next arm.

A future collector must use explicitly numbered small chunks, verify120unique IDs per window and exact scored coverage, and reject missing/truncated/duplicate chunks. That requires a separately reviewed protocol before any new timing schedule. Do not repeat this failed bracket blindly or average window quantiles.

## Next justified investigation

Trace the actual color-target allocation identities, format/extent, originating draw/fill/copy, and dependency boundaries for the42baseline attachment changes, using bounded diagnostic collection. Distinguish a necessary render-to-texture transition from a redundant host reattachment and from driver waiting for prior work. Preserve draw order, fill rectangles, alias/ownership publication, guest timing and all error checks. Do not retry closed FBO pools, omit clears or attribute the GPU issue counters to memory bandwidth alone. Any change must reduce whole-replay owner CPU and wall time, with matching pixels/work and quiet controls, rather than only lowering a setup counter.

Raw local records: outputs/cara-slide-main-profile-20261208/{D2,C0,C1,O1}/. Committed machine-readable summaries are in evidence/gadd-20261208. Original state2c7d825c and cachef380e529 were freshly hash-verified unchanged after the tests. No owned native or observer process remains.

D1's earlier failure was copied-directory ownership: the app could not write its proof captures. Preserving that directory and creating a fresh one as the app UID allowed D2; no save-format fix was needed. The separate native-error dialog lifetime repair passed its synthetic invalid-ROM UI test, but is not performance evidence.
