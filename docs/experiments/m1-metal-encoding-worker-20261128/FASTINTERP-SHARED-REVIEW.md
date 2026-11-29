# Shared FastInterp review — November 29

No distinct broad production edit is justified by the retained evidence reviewed here. Keep the closed variants off. This review ran no compiler, emulator, benchmark or device operation and changed no production source. Exact reviewed source/evidence hashes are in SOURCE-REVIEW.json.

## Current shared core

The eight reviewed interpreter/decoder/type/branch/load/fused/VFP source files are byte-identical between the current private M1 and Mali source checkouts. The M1 source revision at inspection was a4ea85986e6778df452f0c98947e903ffe5b71c5; Mali was 7d7cde456950900bc4390c1bc77a2f4b360185ac. Current M1 CMake and generated layout header both select compact-decoded OFF. This is a build-configuration observation, not a new linked-code or running FastInterp witness. The parent's current JIT renderer replay cannot measure a FastInterp optimization.

Current DISPATCH advances the original record and performs computed-goto dispatch through its decoded bank index. Scalar advancement still charges original ticks and advances guest PC before that dispatch. Source proximity to an operand load or indirect branch cannot establish which contributes a cache stall or branch miss. Do not replace those costs with speculative percentages.

## Closed results that must not be reopened as new candidates

| Route | Retained evidence | Decision |
| --- | --- | --- |
| Zero-offset A32 load | M4 execution CPU 6.094 / 6.095 / 6.095 ms/ref OFF/ON/OFF | CPU-neutral; default off. |
| Four-lane VFP | Actual M1 activation 4,685,810 groups/240refs; CPU difference smaller than scalar-control drift | No demonstrated gain; default off. Gathered share is not a new experiment authorization. |
| Register forwarding | Component forwarding marginal median 0.95% slower; scalar fixture call overhead not real computed dispatch | No engine uplift established; do not repeat fixture or infer full-game gain. |
| Terminal branch fallthrough | Actual signed M4 linked-code and selected parity proof, then retained Gate comparison | Already tested; no interpreter CPU gain. See correction below. |
| Relative20/page-pointer/chaining | Prior rejected/neutral work remains closed under parent experiment ledger | No repeat based on generic code-size or fewer-dispatch arguments. |

## History correction: terminal fallthrough is no longer merely pending

`outputs/cara-fastinterp-terminal-fallthrough-20261124/REVIEW.md` still says its oracle and code generation are pending. Later APPLE-ARM64-CODEGEN.md verifies actual signed OFF/ON images, matching source/fingerprint/Metal libraries and targeted direct branches. It also records 1.59% ExecuteBlock text growth and more static frame-memory sites. These are code-generation facts, not dynamic savings.

The retained physical-M4 GATE-COMPARISON.json has selected LCD/work parity and scored owner CPU 12.6618437 / 12.6988162 / 12.6538847 ms/ref (OFF/ON/OFF). ON versus the better OFF has margin -0.0449315 ms, with OFF drift 0.007959 ms; its explicit improvement-beyond-drift field is false. I independently compared the two runtime PLAN.json files: every setting matches after removing the case label, including extended vertex-cache=0, pipeline-cache=0 and prewarm=0. The first control has a separate large shader hitch; its wall-time difference cannot be claimed as interpreter benefit. Preserve this completed test rather than scheduling the old pending plan again.

## One open validation lead, without a new implementation claim

The existing optional compact decoded-record format has the broadest retained positive signal: historical matched M1 Stories measured 0.5591 ms/ref lower emulation-thread CPU (1.13%), while native ExecuteBlock text grew 3.77%. It reduces records 20→16 bytes and blocks 672→544 bytes without altering guest operations. This is historical private non-LTO M1 source, one title, and not current shipping Apple-device proof. Current checked-in docs still explicitly leave physical-iOS performance unverified. That validation gap is distinct from a new handler implementation or a promise of an across-the-board win. Do not rerun the closed M1 matrix or oracles merely to fill it.

If resumed later, the minimal next release decision is whether the existing compact format helps the intended physical Apple target with its real shipping optimization flags. It needs separate genuine builds, effective-layout/actual linked-code identity, source-matched normally created state, and one independently reviewed same-workload comparison. Keep it separate from renderer changes, VFP and rare load fusion; require fixed100% guest clock, frame skip off, original memory/fault/event/tick behavior, audio, both LCDs and required guest/GPU work. Measure emulation and total process CPU plus frame tails and compare against repeat drift. Current evidence does not authorize promotion or quantify the likely gain.

For a truly new common-handler change, first obtain a current scene-specific instruction-delivery versus decoded-operand/guest-memory signal. The retained Apple report locates LdrImm and shared dispatch landings but explicitly lacks precise per-instruction cache-miss/branch-event attribution. Compact layout or a new register scheme should not be selected merely because a handler has many samples. No new experiment is released by this report.
