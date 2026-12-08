# Capability-aware Gadd color retention: CPU win, tail failure

**Not adopted; private and OFF.** The new guard eliminated a false dependency on stale shadow-image names and saved real CPU time and mean wall time, but increased slow-frame frequency. 10ms graphics CPU and full speed have not been achieved.

## Physical setup and exact work

RG Slide RGSLD005271591 / T820 Mali-G57; JIT, fixed guest CLK100%, 1x, sound, Performance, Adaptive Frame Skip OFF. Both Android builds passed run48138337934, exact runtime source284de72c. Task-only debug package signed with its existing local key; no public package or protected original app data was read/written by the tests. NoOp and all prior FBO experiments OFF. New option alone requires AllowShadow=false, then retains every actual sampler, guest/host alias, size, identity and lifetime check. No new framebuffer or shader change.

Genuine normal-boot c98f594a engine archive1b803900 was verified against the exact APK native bytes and compressed payload digest; no foreign state or header rewrite. One immutable state/cache basis for every case, no input. Driver-private cache warmth unknown; both policies had been used before the quiet quartet. This is a warm workload experiment, not a cold shader measurement.

Z0 OFF PID32023 / Z1 ON32647 completed once each, normal native thread return, no GL callback errors or postexit EGL warnings. At120/240/480/720 both-panel raw compositor bytes and metadata/ticks were exact. NAND/SDMC/sysdata manifests and every original staged/LUT/index/work/reuse/shader/draw count matched. Strong activation:19 retained depth-only draws/ref in scored windows; color attachment calls42→8/ref. This is selected replay correctness, not all-game/full-VRAM proof.

## Complete quiet quartet

Each case ran once, next only after complete preceding measurement/native/cleanup PASS. Exactly600 scored raw frames121..720, full chunk closure, two owner-thread CPU reads; no proof readbacks, per-draw/category clocks or external observers. Native start→stop excludes clone, audits, pulls and readers. Process CPU is lifetime user+system ticks including startup/teardown/all threads; keep it separate from owner ROI CPU.

| Case | Policy | Owner CPU ms/ref | ROI wall ms/ref | p50 ms | p99 ms | Worst ms @ refresh | Native s | Lifetime process CPU s |
|---|---|---:|---:|---:|---:|---:|---:|---:|
| F1 | OFF |27.609164|33.574455|33.320923|39.655000|44.994153 @475|27.595620|34.81|
| M1 | ON |23.876513|32.105631|31.929770|45.520500|62.317461 @551|26.471536|27.25|
| M2 | ON |22.593753|32.258457|32.258692|43.472884|45.877923 @637|26.626574|26.29|
| F2 | OFF |27.769750|33.862463|33.739154|40.682654|44.564346 @189|27.878980|36.26|

Both ON owner CPU and wall means beat both OFF beyond OFF drift (CPU0.160586ms, wall0.288008ms). Average total owner CPU fell about16.1%; mean wall about4.6%. Native duration and lifetime process CPU guards also passed. **p99 and worst guards failed**:39/44 frames above40ms ON versus6/11 OFF;9/1 above45ms ON versus0/0 OFF. This is not explained by just one62ms outlier. Do not promote it, change thresholds, rerun the quartet or claim a smoothness win. Experimental flags were restored OFF, private replay/trace settings cleared and all owned processes closed.

## Attribution, separate from quiet timing

The ordered, fully instrumented Z0/Z1 pair had graphics-command owner CPU20.9282→16.2311ms/ref; guest execution5.2972→5.5166ms. Nested wall spans: StateApply4.4367→2.9323, preparation2.5124→2.1184, Draw17.1805→11.9174, submit5.0232→3.2948; attachment calls42→8 and attachment elapsed3.0002→0.7621ms/ref. These are profiled windows, with selected proof readbacks, and must not be added or represented as a quiet graphics-only result. The quiet owner measurement independently confirms a CPU reduction but includes guest execution and other owner work.

## One additional tail discriminator, no timing retry

N1 PID6155 / owner6200 ran once on the same binary/seed, ON, full existing phase/category counters, **no diagnostic readbacks**, no external observer. Native returned, GL and cleanup checks passed. Worst sampled diagnostic frame383 was47.78ms; graphics CPU15.26, guest CPU5.88, preparation1.98, submit3.24, LUT0.14, explicit GPUWait0.00ms, compile0 and CPU-vertex draws0. Other47ms tails likewise have ordinary preparation/submission and CPU work. At printed precision elapsed/work match, so the recorded pacing sleep does not account for those tails. Persistent uniform waits were zero across all scored windows; total stream-map elapsed was only5.87–6.42ms per120-refresh window. Do not blame the persistent UBO page wait without new evidence.

The missing wall time is not identified. Tail export currently omits per-frame total Draw/vertex-upload/StateApply/attachment wall, mailbox lock/CV acquisition and core compositor/flush. Explicit GPUWait measures selected fence waits, not every driver stall or host scheduling delay. N1 cannot be compared directly to quiet or capture-present timing, nor assign quiet551's cause from a different process.

Source shows a concrete accounting hole: OGLTextureMailbox::GetRenderFrame waits on its CV before entering the current GPUWait scope. Its constructor derives a50ms timeout at frame cap100. That is a possible wait, not proof it happened here. The producer already flushes its normal render fence before publication; do not insert speculative flushes, weaken fences, change presentation order, drop work or enlarge rings blindly. Next source-only measurement plan splits these boundaries and exports the already collected per-frame upload/Draw wall totals. No mailbox or scheduling fix has been implemented or verified.

## Retention and publication

All findings, negative gates, binary/state hashes, complete quiet metrics and no-readback attribution are preserved under evidence/gadd-20261208 and the archived harness. Raw game/media bytes and local signing material are excluded. Main includes only the independently validated Android context-destruction repair (567ab736 / PR144); this performance candidate remains on perf/slide-gadd-state-cost-20261208, OFF. A protected-original-tree hash recheck was blocked by automatic approval review and not retried; no fresh original-tree hash claim is made.
