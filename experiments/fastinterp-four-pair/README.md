# Four-pair load/store fusion experiment

Status: tested, disabled by default. No stable end-to-end speed improvement was established.

The patch recognizes four ordered ARM AL immediate word-load/store pairs and retains all eight decoded instructions. A guarded handler performs the original scalar accesses in order. Stepping, insufficient execution budget, nonordinary pages, page crossings and protected aliases use the scalar path. There is no game-address substitution, CPU JIT, guest-clock change or graphics omission.

`implementation.patch` targets the frozen no-JIT performance baseline identified in `source-binding.json`; it is **not applied to the main source tree**. `cpu_fixture.cpp` is authored test code, not extracted game code. It requires the matching core, decoder and test-memory support.

## Validation

- 2,621 dedicated CPU cases and 66,454 assertions passed, including actual fused execution, overlapping memory, source-register aliasing, MMIO/fault fallbacks, stepping, timer events and explicit instruction-cache invalidation.
- The 22,000-case ARM/Thumb regression executable passed with the feature both disabled and enabled.
- Fresh Stories and Luigi checkpoints matched their retained default-off reference captures and selected CPU state.
- Eighteen successful proof, timing and opening-regression cases completed with the expected controls. Selected registers, VFP registers, CPSR, FPSCR, timer state, HID, output images and persistent files matched between feature states. Game profiles do not expose FPEXC/CP15 or all RAM; the dedicated CPU fixture covers the additional architectural checks.
- Zelda's six-frame boot/file-select regression matched the retained reference and the enabled run. This is the castle/water scene with Link's Rename/Begin menu, not gameplay validation.

## M1 measurements

All timing cases used 100% guest CPU, a 100% speed limit, sound enabled, CPU/shader JIT off, unchanged guest timing, and the same queued renderer, mapped-upload and index-reuse settings. Timed windows had no saves or screenshots. GPU completion was checked at the boundaries. Execution counters were enabled only in separate proof cases.

| Game / check | Fusion off | Fusion on | Result |
| --- | ---: | ---: | --- |
| Stories, first ABBA | 26.9416 ms/refresh | 26.6918 ms/refresh | 0.93% lower wall time |
| Stories, reverse BAAB | 26.6833 ms/refresh | 26.8257 ms/refresh | 0.53% higher wall time |
| Stories, combined eight runs | 26.8125 ms/refresh | 26.7587 ms/refresh | 0.20% nominal difference; no stable gain |
| Luigi, four runs | 29.2012 ms/refresh | 29.6158 ms/refresh | 1.42% higher wall time; no gain |
| Zelda opening/file-select | Six reference captures | Six matching captures | Regression passed |

Proof cases observed 382,787 fused entries in Stories and 488 in Luigi per 120 refreshes; Zelda observed 5,280 in its endpoint window. This illustrates the workload-specific coverage of this particular sequence. Static counts are not runtime cost estimates.

One initial fusion-disabled checkpoint control stalled and required termination. Its evidence was preserved; subsequent bounded direct/queued controls and all reported proof/timing cases completed. No cause was established, and no unrelated engine or timing change was introduced to hide it.

## Decision

Keep `CARA_FASTINTERP_LDR_STR_FOUR_PAIRS` off. The candidate preserves the tested behavior, but its timing result does not justify enabling it. The evidence does not establish that fusion in general is ineffective; this handler and eligibility pattern did not produce a reliable frame-time gain.
