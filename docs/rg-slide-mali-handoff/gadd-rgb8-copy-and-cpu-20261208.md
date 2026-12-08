# Gadd RGB8 copying: queue pressure remains

Physical RG Slide / Unisoc T820 / Mali-G57, December 8, 2026. JIT, fixed guest CLK100%, 1×, sound, Performance Mode, frame skip off. The player app and protected private data were untouched. This is the continuation of the closed [copy census](gadd-copy-image-plan-20261208.md), not a repeat of the RGBA8 trial.

## Correctness passed; adoption did not

Runtime source969f37a92cb7e919a0a8a095c632a36e615fccc2, both Android builds passed in [run48166091671](https://github.com/dmikey/cara/actions/runs/48166091671). Exact installed native SHA and genuine matching archive are bound by RGB8-BINARY.json and RGB8-GADD-READY.json under [the evidence archive](evidence/gadd-20261208/rgb8-copy/ARCHIVE-MANIFEST.json). No archive header was changed. Earlier color-retention and idle-window CPU-saving paths remain ON in both arms; accepted UBO/layout/state/packed fetch remain ON.

B4 OFF and B5 ON each returned normally after721 refreshes. Four raw both-LCD outputs and metadata/ticks at120/240/480/720 match exactly, as do all logged non-timing work vectors and guest-file digests. The four-frame census observes8 eligible RGB8 copies and8 actual image copies in ON, zero in OFF, with zero recorder failures and GL errors. The old framebuffer route is retained for every rejected case. This is selected replay parity, not every-title proof.

The sole quiet OFF/ON/ON/OFF quartet used the same local shader seed, no per-draw/category clocks, readbacks, census or external observers. Each arm retains600 complete scored refreshes121–720, full native and cleanup gates:

| Case | RGB8 copy | Owner CPU ms/ref | Full work wall ms/ref | p99 ms | Worst ms / refresh |
| --- | --- | ---: | ---: | ---: | --- |
| J3 | OFF |23.171012|29.768633|35.267424|40.495193 /263|
| K3 | ON |22.879834|29.364783|36.951654|42.847769 /331|
| K4 | ON |24.181379|29.309063|36.395885|40.134231 /485|
| J4 | OFF |23.723632|30.107410|36.962846|41.711654 /263|

Mean wall falls about2%, but owner CPU and frame-tail improvement fail the prospective beyond-OFF-drift gates. **Close this route OFF.** No repeat, relaxed gate, mainline adoption or public default change. The earlier CPU-saving paths were not removed to make this comparison. Roughly29–30ms per refresh still exceeds16.7ms; the owner alone uses about23ms of CPU. Removing only off-core sleeps cannot close that budget.

## Where the wait lands afterward

R4 is one separate production-like attribution replay, not a timing retry. RGB8+color+idle are ON, all detailed renderer timers/readbacks are OFF. An8-second owner/presenter CPU-clock199Hz and scheduler trace starts after241, alongside a bounded devicewide GPU counter sampler. Native and observers close normally; exact stripped/unstripped/recorded ELF identity matches;4385 total samples, zero lost. Full600 frame records close, but observer timings are diagnostic only.

All2487 sampled owner switch intervals join. Of1323.392ms complete owner off-core time,688.769ms lands in the byte-remap draw and567.072ms in remaining framebuffer blits. Image-copy calls are no longer the principal sampled waiting point. These scheduler intervals include blocking and preemption; they are neither isolated GPU operation durations nor recoverable savings. Do not subtract them from the older A4 trace taken with a different policy/observer composition.

The79 valid GPU samples span7.898254s of driver measurement intervals. Core-active cycles / (4×GPU-active cycles)=95.11%; fragment-queue issue-wait / GPU-active=74.05%; tiler position-shading wait / GPU-active=54.89%. Reported weighted ALU utilization is21.87%, external reads1352.61MB/s and writes1571.07MB/s. These overlapping devicewide metrics include compositor and stalled/pending work. Without live GPU frequency they do not prove95% wall utilization, shader execution fractions or bandwidth saturation. The strong result is continuing queue/dependency pressure despite changing the copy API.

The retained V0 copy identities further rule out a simple first-use-allocation story in that window: the dominant RGB8 copies reuse three destination texture names. The same source/destination pair returns in.042ms in one refresh and4.675ms in another. Source resolution and acquisition were microseconds, with no observed CPU downloads. This does not identify all preceding GPU writers.

## Active CPU remains significant

The retained R4 CPU-clock stream contains1332 owner samples. Self samples land33.78% in the Mali driver,29.88% in libmain,18.92% in libc and16.52% in unresolved/JIT address space. Unresolved samples remain unknown; do not label them all guest execution.

First native caller contexts include AccelerateDrawBatchInternal24.25%, packed vertex preparation5.18%, upload-order comparison4.35%, and state Apply/SubApply2.70%/2.93%. Inclusive GL call contexts include DrawArrays8.11%, DrawElements6.98%, TexSubImage2D5.03%, framebuffer attachment2.48%, and BlitFramebuffer1.95%. These families overlap; do not add inclusive GL contexts to native/self categories or convert sample shares into promised milliseconds. Comparisons and packing are measured CPU opportunities, but previously closed buffer/vertex variants remain closed until a distinct change is justified.

One new specific lead is **__emutls_get_address:27 self samples,2.03%;4.05% first-native-caller context including callees**. Nineteen of those27 self stacks directly identify PICA register-write completion-policy reads or their TLS initialization wrapper. The source checks the policy on every scalar register write. A private source-only proposal resolves a pointer to the same thread-local object once per list and still reads its live render flag at both original accounting points. It does not cache a policy value, disable completion timing, omit command charges, or change transfers/draws. The patch is **not applied, compiled or enabled**. [Source review and required gates](evidence/gadd-20261208/rgb8-copy/PICA-COMPLETION-REFERENCE-SOURCE-REVIEW.json).

A nearest-text-label draft misnamed the TLS routine as the preceding __udivti3. That draft was withheld and retained. Reanalysis uses exact unstripped ELF STT_FUNC sizes and actual binary hash, resolving the local function as __emutls_get_address. Driver/API counts are unchanged. This was offline analysis only, not a device retry.

## What must be established next

Do not rerun the old timestamp interval experiment: its16.777216ms quantization cannot resolve the remaining few milliseconds, and whole-interval timestamps include submission gaps. A useful GPU probe must identify the actual prior draw/attachment writer and distinguish the required remap execution from inherited backlog, with bounded records and no forced finish. Current ValidateSurface already removes validated intervals and early-outs when fully valid; it is unsafe to skip later remaps without identifying the intervening invalidation/writer.

For the separate CPU lead, review generated AArch64 and test the actual scalar null/reference paths, including live policy changes at callback boundaries and partial counter-overflow behavior. Only then build a new isolated binary, acquire a genuine matching archive, prove both LCD/work/tick parity and run one prospective quiet bracket. A lower TLS sample count alone is not success: full owner CPU, full-work wall and tails must improve without shifting the wait.

All failures are retained: the pair checker first referenced old Y1 instead of B5; only that owner-receipt path was corrected and original proof bytes reanalyzed. The V0 dependency analyzer first expected a nonexistent per-request download_bytes field; the actual complete downloads list and global counter were used instead. No native retry or gate weakening occurred. Own debug config is restored with replay, observers and RGB8 copy OFF; earlier private CPU-saving paths remain ON. No owned process remains. Public apps/defaults are unchanged.
