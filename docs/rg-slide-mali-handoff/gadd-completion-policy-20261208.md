# Gadd completion-policy lookup: lower owner CPU, worse frame tails

Physical RG Slide / Unisoc T820 / Mali-G57. JIT, fixed guest CPU100%,1×, sound, Performance Mode, frame skip OFF. Existing UBO/layout/state/packed-fetch reuse and private color-retention/idle-window paths stay ON in both policies. RGB8 copy-image stays OFF following its closed trial. No public app or default was changed.

## Actual source and correctness

Runtime e0c2f4b3a926f9a6bce1a2c9981a5c9e6fa7cbd2, [Android run48175184493](https://github.com/dmikey/cara/actions/runs/48175184493), both Atlas and GLES32 PASS. Private task-signed org.cara.emu.debug only. The exact actual AArch64 code resolves the selected completion-policy TLS address once per list, passes it in x5 and keeps it in x23 in the scalar handler. Both original command/draw accounting points read the live render byte. Null retains original TLS initialization/access. Invalid IDs still return first; callbacks can still change the same object before the second read. No clock, guest memory access, command charge, draw or effect was removed. The scalar body is byte-exact after normalizing the two policy accesses and added parameter.

The new CPU-only actual scalar oracle passed104 cases, including whole PICA serialization, live hook mutations, invalid IDs, command overflow before hook/store and draw overflow after the live-policy hook. This runs the actual command processor in a separate Mac CPU target, not a replacement algorithm or physical GPU test. Exact-binary disassembly separately verifies Android code generation. CPU gate job147863417959 in [run48175182082](https://github.com/dmikey/cara/actions/runs/48175182082) PASS. Unrelated broad Mac/iOS jobs failed the preexisting generated GL command-queue drift test before compilation; do not report the entire workflow green.

The changed core fingerprint81acdbbd... required one new genuine normal boot, title/file1/start to stationary Gadd “Where to, Luigi?”, and normal Save State into the empty task slot1. Archive SHA8ecdfcd94699df84d0bba5545544556ad88d7bf876cb32c024ac594b108c5085,28,937,106B; packed header, compressed digest, decompressed165,718,191B payload, actual binary fingerprint and backend2 verified. No foreign archive/header modification. This setup process was closed after completed atomic save; it is not a clean native-return performance receipt.

I5 OFF/I6 ON correctness each runs once to721. Raw both-LCD bytes, metadata and guest ticks at120/240/480/720 match exactly; all logged non-timing required draw/upload/LUT/index/work vectors and guest file digests match. Actual owner-bound enable0/1 markers, GL0, native returned and owned cleanup all PASS. The expected lower panel is maroon at this conversation. This is selected output/tick/work parity, not complete guest CPU/VRAM proof.

## One quiet quartet, closed

No detailed renderer/category clocks, census, pixel readbacks or external profiler in these four cases. Each contains600 complete raw scored refreshes121–720,36 export chunks and exactly two owner CPU/host-wall ROI clock reads at120/720. Each next case was gated on the preceding full native and measurement PASS; no retries.

| Case | Reference | Owner CPU ms/ref | Wall ms/ref | p50 ms | p99 ms | Worst ms / refresh |
| --- | --- | ---: | ---: | ---: | ---: | --- |
| L5 | OFF |24.887544|29.959605|29.919020|35.012807|40.012539 /223|
| N5 | ON |23.907750|31.380090|29.657212|43.846269|46.839693 /211|
| N6 | ON |23.918408|31.875053|30.464674|44.489076|47.708769 /211|
| L6 | OFF |24.838146|29.780950|29.720866|34.946692|39.280384 /465|

Owner CPU averages24.862845→23.913079ms, a reduction of**.949766ms/ref (3.82%)**, beyond the.049399ms OFF drift. Whole-work wall averages29.870277→31.627571ms: a**1.757294ms regression**. The wall-minus-owner-CPU gap grows about2.707ms/ref; that gap includes off-core scheduling/blocking and is not automatically GPU execution or recoverable wait. Native launch-to-stop and lifetime-process CPU guards also fail. Lifetime CPU includes startup/teardown and other threads, so never subtract it directly from the narrower owner ROI.

**Adoption fails. Leave the lookup option default OFF. Do not repeat or loosen this quartet.** The lower owner CPU is observed within this bracket but is not an end-to-end speedup. The later direct remap trace exposes different host copy paths between controls; an isolated causal lookup saving is therefore not established. This does not reach16.7ms. [Full prospective gates, measurements and verdict](evidence/gadd-20261208/completion-policy/COMPLETION-TIMING-DECISION.json).

## The regression follows refresh parity

The complete retained frame records expose a specific pattern rather than only a worse percentile:

| Case | Even mean ms | Odd mean ms | Even / odd count over40ms |
| --- | ---: | ---: | --- |
| L5 OFF |29.298666|30.620526|0 /1|
| N5 ON |25.359281|37.400868|0 /70|
| N6 ON |25.398808|38.351362|1 /138|
| L6 OFF |29.093378|30.468526|0 /0|

All57 refreshes exceeding40ms in **both ON runs** are odd; both worst refreshes are211. This identifies replay refreshes, not GPU commands or a shader. It does not prove that only odd frames render: adjacent captured pixel bytes differ.

Because the first four pixel checkpoints were all even, one separately planned R7 OFF/R8 ON **correctness-only** pair checks211/212/413/414. Both LCDs, raw metadata/ticks, work vectors and guest files match exactly; native/GL/cleanup gates PASS. This is new odd/even output coverage prompted by the retained pattern, not a quiet timing retry. No performance benefit is inferred from instrumented correctness runs.

## Next attribution and preserved failures

The next diagnosis must capture all **app** threads, rather than only NativeEmulation and the Java/presenter thread. The retained R4 trace, rejoined against independent raw perf CPU records and exact sized ELF symbols, confirms its owner samples were97.45% on CPU7; it does not establish a scheduling problem in the new ON case. Capture after121 so the profile contains the early regression window; keep both-LCD checks outside that profiler interval. Attribute detailed boundary tails, byte-remap formats/bytes/last-writer coverage and driver thread CPU separately. Do not infer real GPU frequency, shader duration or saturated bandwidth from active-cycle ratios.

The existing remap observer's rows were exported only inside ordered-worker mode. The first JNI-only export build7b5c9a85 passed both Android builds but failed its offline activation gate: the normal APK defaults caraOrderedGles OFF, compiling both the underlying hooks and attempted export out. No install/native case ran with that diagnostic. Corrected source b0f31c86 enables only optional Android observer definitions/hooks and moves direct export outside that worker compile guard; it does not enable a worker or change GL operations. Core hashes change, so it requires a new genuine matching archive. Old quiet211 is motivation; a new seed is not an identical guest phase for cross-source timing subtraction.

Other staging failures are retained: the first audit incorrectly required an Android selftest entry that the linker legitimately strips; actual scalar CPU execution remains separately required. An ELF literal reader initially omitted SHF_ALLOC and stopped on ambiguous debug sections. The state checker initially applied backend offset180 to the Boost payload instead of the packed header; source-corrected retained-byte analysis verified header backend2. No binary/state bytes changed and no native stage was retried for these offline failures. The unregistered standalone GitHub workflow dispatch404 was replaced with a narrow job in the existing registered workflow. The early LOG_INFO-only Android activation marker was corrected before first native execution. All source/build records remain in Git history and the evidence archive.

## Completed backlog follow-up

[The all-thread/remap diagnosis](gadd-remap-backlog-20261208.md) is now closed: selected output and logged guest work match, but R6 performs two extra linear remaps per refresh. That physical-work mismatch must be resolved before claiming isolated policy or scheduler benefits. The follow-up records blit/clear waits, driver-thread placement, exact limits and the next bounded provenance question.

The subsequent [layout trace](gadd-shifted-view-cycle-20261208.md) reproduced the extra remaps with the opposite completion-policy association. The copy-path difference must not be presented as caused by lookup ON or OFF.
