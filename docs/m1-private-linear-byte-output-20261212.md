# Fresh Private linear GPU outputs: component passed, engine performance unverified

December 12, 2026. The isolated default-OFF source candidate passed **1,595 checks, 24 actual production-kernel Shared/Private pairs and 144 explicit CPU export ranges** on the M1. This proves the focused GPU byte/export/lifetime behavior covered below. It does not establish gameplay parity, eligible-output coverage, fewer kernel milliseconds or a performance win. No engine build, installation, public setting or default activation occurred.

## The source lead and narrow scope

The preceding matched warm M1 diagnostic found 711 genuine-kernel-bearing samples under asynchronous Metal submission, including 479 with memory wire/map/unmap frames; OpenGL had 181 submission samples and four in that subfamily. These are overlapping source axes and statistical incidences, not measured API durations. Owner resource-create samples totaled 143; AllocateBytes was the nearest application caller in 107 owner kernel-bearing samples. Exact resource identity is not joined to the asynchronous stacks.

This candidate follows the previously source-only fresh Private-output design, rather than reopening failed output pools, depth scratch, heaps or submission variants. Each generation still gets a fresh immutable allocation. Only the existing `cara_pica_display_to_linear_bytes` RGB8/RGBA8 path may allocate Private+Tracked bytes behind `CARA_METAL_PRIVATE_LINEAR_BYTE_OUTPUT=1`. The complete dense width×height×bpp must equal the destination size, which must be divisible by four and at most 16MiB. Odd-length linear RGB8, padding, striped data, generic RGB565, CPU-built buffers, validation words and every other AllocateBytes user retain Shared storage. The original kernel and complete dispatch remain unchanged. The older design's RGB565 starting suggestion is not applied to this bpp3/4 kernel.

A closed allocation token binds exact buffer, interval and queue. Publication verifies the dense row, buffer identity and generation, then preserves commit, Track, native seal, authority publication, attachment/texture invalidation and write notices. No published backing is overwritten, recycled or pooled. The token cannot adopt an arbitrary allocation or replace its exporter with an opaque callback.

Real CPU export retains original Covers and producer/predecessor validation, and the typed callback independently rejects substituted resource/queue/generation or incomplete/failed producers. It copies an enclosing four-byte-aligned range from Private into one fresh Shared scratch on the same queue, checks the new command completed without error, and memcpy's only requested bytes. No Private.contents access, stale-RAM fallback or permanent CPU mirror is introduced. Existing raw GPU transfer/decode/LCD consumers keep their range/device/queue/tracked-producer checks and leases. Mixed owner/RAM assembly remains Shared.

## Actual component proof

The final component used synthetic source pixels and the unchanged production metallib, not authored game draws or a substitute shader. Three dimensions (64×8, 256×416 and 400×240), RGB8/RGBA8, no/2-to-1 horizontal scaling and both flips give 24 pairs. Each pair executes the same original full byte kernel to Shared control and Private candidate output. Full bytes match after an actual same-queue GPU consumer. Six explicit CPU ranges per pair include full range, first/last byte, odd offsets/counts and partial pixels; all requested bytes and surrounding sentinels match. Additional real authority reads exercise RAM gaps, post-CPU-write alias splitting and materialization coverage.

A held producer and raw GPU consumer test pending/resource lifetime. Actual zero-word predecessor receipts permit export. A separate pending predecessor is given a one-word validation failure from a legitimate RAM-prefix callback after NativeSegments takes its pending snapshot; the real export fails, leaves the GPU output byte untouched, never falls back to RAM for GPU bytes and permanently poisons the authority. This is a receipt failure fixture, not a deliberately faulted GPU or physical OOM test.

Independent event-release threads are armed before commits, have two-second bounds, autorelease pools and RAII release/join. Any watchdog expiry is a hard failure; none expired. Metal API/GPU validation and ASan/UBSan on the new helper/fixture were enabled. Retained static engine libraries were not sanitizer rebuilt. The component uses the ordinary authority path; the native lane's private seal is source-preserved, not runtime exercised by this harness.

Compile/link, dependency audit and GPU component all exited zero, reaped unforced with empty owned groups. Observed stage wall times were 4.923s, 0.591s and 1.183s respectively; these are not GPU execution or gameplay performance measurements. The final gate SHA-256 is `ef63f0310fa87203ce482e9df6e64d7fd4cfb2d1c8d8afe3ed510d353d14d1e8`.

## Failed attempts and loader correction

All drafts, failed receipts and exact source bindings are retained. Two fixture ordering mistakes were caught before execution: completing the failed producer before the authority read would throw during the initial status scan, and an event was checked after first use. The corrected failure callback and actual post-alias byte checks were frozen before the first real component.

The first actual 24-pair attempt exceeded its fixed 90s GPU-process deadline with only Metal validation-enable logs. Its owned PID59670 was terminated/reaped, exit -15 and empty group. That timeout's blocked phase remains unknown; no byte or timing success was inferred.

A separate one-case phase/watchdog diagnostic then exited SIGABRT before its first main-body marker. The exact PID62318 crash report shows SDL2-compat `dllinit` in dyld initialization; its loaded-image UUID matches the actual binary. Read-only nm/otool showed zero imported SDL symbols but an inherited SDL dylib load. Removing **only the unused SDL2main.a and SDL2.dylib link entries from this standalone fixture** fixed its host loader. Production engine/app libraries were unchanged. A mandatory nm/otool audit rejects any SDL import/load and retains Metal create-device and Foundation NSURL dependencies before GPU launch. The corrected one-case diagnostic passed 75 checks, one pair and six spans; only the subsequent full component establishes the 24/144 result above. No failed attempt was retroactively promoted or retried unchanged.

## Before any engine promotion

Private storage on UMA is not a promise of less work. The actual scene's eligible outputs and CPU readback demand remain unmeasured. Existing ExportFlushBytes takes exact raw-buffer exports, so many small reads could increase readback cost.

The existing texture visibility exporter also uses a synchronous producer-queue command outside Reserve/Track at the guest CPU visibility boundary. This candidate follows that narrow contract; it does not generally bypass asynchronous queue policy. Before any engine comparison, observe actual eligible/private output counts and bytes, readback requested/aligned counts and bytes, commit/completed/error closure, total transaction and wait wall/actual-thread CPU, and original producer/predecessor waits separately. Zero queue-CSV wait cannot prove savings when new waits happen outside it. Verify resource limits, all guest work/state/ticks, both selected LCDs, files and whole-process/native lifetime/frame-tail guards together.

The known retained Metal/OpenGL lower-screen clear-color difference remains separate. This component does not establish full-renderer cross-API pixels or fix that compatibility gap. Installed apps/data and old engine products were untouched. The candidate stays default OFF; the next stage is observer/source review, not an accepted gameplay or performance result.

## Actual engine follow-up: closed default OFF

The later isolated JIT engine and fixed normal-boot OFF/ON demand pair passed selected both-LCD/work/ownership gates. Actual output count and draw-group submissions did not change, and warm process/owner/kernel CPU was effectively flat. The route is closed default OFF with no quiet cohort or promotion. See [the accounting follow-up](m1-private-byte-accounting-20261212.md) for measured values and cold/order limitations. The component proof establishes correctness of the covered transactions, not performance benefit.
