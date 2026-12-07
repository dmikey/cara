# Stories producer and shader-cache investigation

## Test conditions

Apple M1, native OpenGL renderer and FastInterp, CPU and shader JIT disabled, sound enabled, normal guest CPU 100%, speed cap100%. A separately gated 50% guest-clock arm is diagnostic only. Comparisons use identical checkpoint bytes, camera, scripted input and normal rendering settings within each build. New engine fingerprints are booted normally to generate their own checkpoints; compatibility checks are not bypassed.

Pixel comparisons establish parity with the existing renderer at the sampled points, not perfect hardware accuracy. Existing shadow-mode limitations remain part of that baseline. The iPad and Android test environments were not used.

## Confirmed shader-cache defect

`PicaShaderConfigCommon::Init` initialized named fields but left ABI padding unchanged while the cache hashed the full key representation. On the tested arm64 layout, seven padding bytes in the 96-byte common key could depend on its previous storage contents. The same shader semantics could therefore produce different keys.

The initializer now clears its complete object representation before assigning every named field, with trivial-copyability and standard-layout assertions. The regression uses nine semantic variants, sixteen poisoned-storage patterns per variant and A/B/A reuse. It checks named values, output sentinels, in-place hashes and distinct semantic keys without assuming a specific struct size or padding offsets. The original generator fails the isolated optimized regression; the corrected generator passes. Existing generated shader source is unchanged. This is a correctness/cache-consistency fix; no sustained regular-path speed gain is claimed from it.

## Producer rates and actual wake-ups

Closed three-VBlank intervals cover approximately 50 ms of guest time:

| Observation |100% guest CPU|50% diagnostic|
|---|---:|---:|
|Outer update entries|10|6|
|PICA command lists|45|27|
|Cache-flush commands|45|27|
|Display-transfer commands|15|9|
|PICA draw triggers|3050|1830|
|Accelerated triangle-order entries|7221780|4333068|
|Producer thread1 short IPC timer resumes|80|48|
|Producer thread11 short IPC timer resumes|50|30|

All totals scale by0.6 in this short window. Aggregate work per outer entry stays at305draw triggers and722178triangle-order entries. Entries, PICA lists, draws, transfers, swaps and unique displayed images are different quantities. These observations do not establish200rendered frames per second or removable duplicate frames.

Every observed producer timer matches its existing39,000 ns WaitIPC arm, actual firing timer, original deadline and ReadyQueued transition. Lateness is 0–21 guest cycles at 100% and 0–72 at 50%; no early producer timer fires were found. Per outer entry there are eight such resumes on thread1 and five on thread11 in both arms. Arbiter waits resume through signals; no arbiter timeouts occur in these intervals. Other event wake causes and two timer arms preceding capture remain explicitly unknown.

The inherited GSP path drains accepted commands synchronously. P3D is signaled when the parser reaches `trigger_irq`, which is distinct from a measured physical PICA completion time or host GPU fence. Accepted queue samples showing zero or one command do not prove hardware queue depth or absence of failed guest enqueue attempts. A guessed GPU delay, FPS clamp or dropped draw is not justified by this trace.

## Ordered shader-stream experiment

An opt-in command-stream path preserves every original shader-word read, backing-register write, dirty action, mirror and index advance while avoiding repeated generic dispatch for eligible full-mask ungrouped VS program/swizzle payloads. Observer, partial-mask, grouped, capacity, truncation and alignment cases decline to the original path.

The actual-engine regression passes 1,079 cases and 3,425 per-word whole-PICA state comparisons. In Stories it handles 1,311,400 extra shader words over 120 refreshes. ON/OFF sampled pixels, CPU display buffers, guest state, draw/effect counters and save files match.

Two quiet run orders at100% CPU with sound show CPU mean reductions of 0.083 ms and 0.234 ms per refresh. The eight-run combined mean is27.543→27.384ms(0.58%); wall mean27.891→27.586ms. Variance is significant relative to this small difference. The candidate remains experimental and is not enabled by default. This does not reach full speed.

## Remaining higher-cost target

A separate 100% clock-diagnostic copy ledger (core fingerprint `eb0d8bf0978e03d88c44f03720047233b899964b891f29c819246cbe21566637`) has 201 fragments, of which 46 are prefix/unjoined observations. The 155 exactly joined copy fragments feed 145 distinct draws, all nonindexed four-vertex strips without a geometry shader: 35 nearest-filter and 120 bilinear-filter copies. The filter classification is matched to the actual texture units referencing each copied destination; unit zero alone misclassifies 30 copies. Indexed-quad support is therefore not a demonstrated missing dominant case in this sample. Joined copy work accounts for approximately 6.92 ms of owner-thread CPU over three completed intervals; this is instrumented CPU time, not GPU duration.

The next discriminator is the prepared vertex/UV/clip/W state and every texture unit referencing a borrowed view, alongside an independent numerical filtering oracle for bilinear owner-view reuse. Logical clamp and owner-coordinate transforms alone do not guarantee identical hardware filtering, especially when the owner height is 912 and logical views are powers of two. Preserve exact pixels, untouched GPU-owned bytes, aliases and synchronization before extending residency.

## Follow-up numerical and coherence checks

Two smaller census windows cover all 155 matched copy fragments without overflowing the existing 128-record bound. Their normalized 28,965-row guest traces, checkpoint, selected state, images and persistent files match. Among the nearest fragments, 25 use the currently captured five-MOV shader family; 20 have conditionally disjoint rational bounds and five overlap. These are not automatically certified borrow permissions.

An original-data GPU oracle compares real GL_LINEAR sampling of an isolated logical texture with sampling a larger owner view, using RGBA8 and raw RGBA32F outputs. Its initial 576 cases have 48 mismatches, all from deliberately rejected repeat seams. A stronger 1,792-case phase-boundary and non-dyadic test finds 216 mismatches, including translated power-of-two views and 912-row owners. The tested zero-origin power-of-two owner/view pairs remain exact. General normalized owner-view sampling must therefore stay rejected; sampled geometric equivalence does not establish numerical equivalence.

An authored 80-byte homebrew bootstrap now runs a real loader, GPU register command list, accelerated triangle and partial-write/read coherence check without a game ROM, BIOS, guest execution or time advancement. The written texel, untouched GPU neighbor and outside RAM canary match their independent expected values; all four cores' ARM/VFP/CPSR registers and ticks remain unchanged, with no GL error. This is an actual-engine synthetic host batch, not a guest refresh or a GSP queue/wake-up test.

## Driver queries and concurrency

A passive current-build census forwards each GL call unchanged and records its caller, query name and optional thread CPU time. The probe preserves sampled images, guest state, counters and persistent files in both Stories and Luigi. Across 120 refreshes, Stories makes 105,014 intercepted queries (about 875 per refresh), costing approximately 0.215 ms per refresh including timing and audit overhead. Luigi makes 68,608 (about 572 per refresh), costing approximately 0.142 ms. These calls are not the missing direct-thread CPU budget.

The calls are nevertheless important for a worker queue. An earlier native GL queue already moved driver calls to one context owner while leaving PICA and cache bookkeeping on the producer. It preserved sampled behavior but more than doubled elapsed time, paying roughly 598 blocking query round trips per refresh. Its queue was not capacity-blocked. Repeating that granularity or increasing queue memory is not supported by the evidence.

Current caller attribution identifies checked texture blits, stream-buffer unmap checks, LUT uploads and depth conversion. Stories uses the depth converter in this sample; Luigi does not. A follow-up may group complete GL-only operations while retaining every real query and restore. Stateful helpers require an exclusive synchronized handoff through complete restoration, with the producer blocked. Asynchronous uploads require owned data and no producer metadata access. This is a staged concurrency experiment, with no speed claim until completed-work timing and correctness are tested.

The numerical zero-origin bilinear cases also remain guarded. A filtered access can select a neighboring owner texel at the logical view boundary even when that neighbor has zero weight. Conservative read bounds must include that neighbor before proving disjoint writes. The [NV texture-barrier specification](https://registry.khronos.org/OpenGL/extensions/NV/NV_texture_barrier.txt), [ARB specification](https://registry.khronos.org/OpenGL/extensions/ARB/ARB_texture_barrier.txt) and [core GL filtering rules, section 8.14.2](https://registry.khronos.org/OpenGL/specs/gl/glspec46.core.pdf) provide no explicit zero-weight-neighbor exemption. No such path has been enabled.

## Reproduction identities

Wait diagnostic core fingerprint: `f364a00696db8e3aaa8dae14ee770fee28e4558a4e511202de8891cb525bda2f`.

Shader-stream candidate core fingerprint: `dc4bd2789bd59003155632f6dddfd798ce4450ce9f009dd8c92c11f91e05f058`.

The production key fix is separate from these experimental builds. Full repository builds and CI for the newly applied source patch remain pending; isolated CPU regressions and private M1 builds are not GitHub check results.
