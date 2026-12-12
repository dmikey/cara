# Private byte-output demand and wait accounting

December 12, 2026. Source-only engine integration with a new CPU instrumentation proof; no new engine build or gameplay/performance result yet. The Private GPU byte-output candidate and this observer remain **default OFF**.

The original full component's 1,595 GPU checks, 24 exact original-kernel pairs and 144 explicit CPU export ranges are reused from commit600efda3. They were not repeated. The source-equivalence gate removes only enumerated observation calls and the first actual-resource log marker and then matches all four tested algorithm files byte for byte. No original allocation, GPU operation, predicate, producer/predecessor check, wait, error return, publication or CPU copy is removed.

## What is measured

`CARA_METAL_PRIVATE_BYTE_OBSERVER=1`, together with the existing FRAME_COST diagnostic, exports process-cumulative metrics. Eligible outputs/bytes and actual Private allocations/bytes distinguish the requested option from resource use. All raw-buffer producer validation is observed, split into Shared and Private calls, including original Covers/size/producer/predecessor admission. Those intervals end before the exporter.

Private callback metrics separately record requested/aligned bytes, commit attempts, commits, successful completion versus failed original completion/error check, unclosed commands, wait begin/end, callback success/failure, and whole transaction plus readback-wait wall/actual calling-thread CPU nanoseconds. The observer receives results from the existing original Metal checks; it never queries command properties, adds a command or wait, retires a queue slot, changes authority or repairs a failure. Wait time is nested in transaction time, not additive with it or process CPU. Raw validation is separate from that callback scope.

Global atomics retain observations across translation units and callbacks. Clock failure/backward time, counter overflow, different caller thread, invalid sequence and unclosed commands are explicit invalid-data counters. Accepted diagnosis requires these zero; cumulative snapshots are not reset during gameplay. A process is the collection scope, not a game-global persistent cache.

When disabled, no observer clocks/counters or extra Metal property queries execute. Cached Enabled branches, scope bookkeeping and one identical first-eligible actual-resource log marker remain; this is not a zero-instruction-overhead claim. The physical marker reports false/true from the actual optional Private resource after allocation, rather than merely echoing an environment variable. It appears once per owner thread. Missing/filtered/ambiguous markers must fail a later activation gate.

Fine diagnostics must be separate from benefit timing, with observer off in both timing arms. New readback waits occur at the existing synchronous CPU visibility boundary outside ordinary queue-policy CSV. Zero queue CSV wait is therefore not evidence that waiting disappeared. Full process/owner CPU, kernel CPU, native lifetime, wall/frame tails and explicit new readback observations must be considered together.

## Proportional CPU proof

A standalone C++ unit compiled the shared frame-cost/observer headers without linking Metal or creating any GPU/guest context. It used actual monotonic and thread CPU clocks, with explicitly synthetic commit/wait-result signals solely to exercise the ledger. Eight disabled checks confirmed zero observer state/clocks/exported fields; nineteen enabled checks covered real-clock scopes, byte/count schema, successful and precommit-failed transitions, unclosed wait/command detection, foreign caller, overflow without wrapping and backward-clock rejection. ASan/UBSan were enabled. These 27 checks are not a GPU proof or a speed benchmark.

The initial standalone compile failed because its command omitted the explicit SDK context and could not find `<array>`; it exited1/reaped/unforced/empty before any CPU case. That failed plan, gate and receipt remain intact. A distinct source-reviewed correction added only the exact existing MacOSX27.2 SDK `-isysroot` used by the successful engine/component, without changing source, compiler, tests, bounds or sanitizers.

The corrected compile and disabled/enabled cases all passed, exited0/reaped unforced and left empty owned groups. Stage wall times were1.732s/0.568s/0.575s. Gate SHA-256: `bb1823541cb8fc5bd14a9629d3f39d7686f62638b4837695cece46a9826fcb08`. No full GPU fixture was rerun.

## Next engine gate

A clean isolated JIT Metal/OpenGL build must use normal CMake-generated fingerprints and fresh output paths. Policy-reference lookup optimization stays fixed OFF in all future controls. One same-new-binary normal-boot observer OFF/ON-candidate correctness/activation pair must retain all guest state/work/ticks/uploads, selected both-LCD pixels and persistent files, plus the positive allocation marker, eligible/readback demand and command/error closure. Existing apps/data and old products must stay unchanged. The retained maroon Metal versus black OpenGL lower-screen clear remains disclosed, not promoted as cross-renderer pixel parity.

Prospective performance acceptance is retained separately. Primary timing uses fixed100% guest CPU, JIT, all four timers, sound,1x, cap100 and frame skip OFF, with all verified private flags identical. It requires original host-idle admission, complete OFF/ON/ON/OFF controls, whole-process CPU savings beyond OFF drift plus independent native wall/lifetime support, kernel non-regression, whole/warm/late frame-tail guards and no migrated wait. Incomplete controls cannot establish a win. Source kernel wiring samples remain a lead rather than demonstrated recoverable time. No build, runtime promotion or public activation is authorized by the CPU proof alone.
