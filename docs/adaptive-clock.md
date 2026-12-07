# Adaptive guest CPU

**Menu → Enable adaptive guest CPU (50–100%)** enables a remembered, optional host policy. It is off by default. The HUD displays the current percentage while enabled. Disabling it restores 100% immediately.

The controller measures CPU and renderer work between emulated display refreshes, excluding the frontend's pacing sleep. It waits through startup, requires sustained overload, then lowers the guest CPU budget in small steps, down to 50%. Sustained spare time gradually raises it to 100%. Pauses and save-state operations reset the measurement window. Loading a state keeps the current adaptive choice and reapplies its current clock.

This changes how much CPU work the game can execute per emulated second. It keeps GPU, audio and other scheduled hardware events at their normal clock. A game can respond by reducing its own internal frame rate, changing timing, or behaving differently. GPU-bound effects may still be slow. A 100% speed reading with a reduced guest CPU clock does not mean full original CPU performance; the HUD shows both values.

The policy is independent of UIKit and the engine. Clock changes are applied on the emulation thread, consistently across all four CPU timers. Fractional cycles are retained instead of discarded, and the 100% path keeps the original accounting. No executable memory or JIT is involved.

## Validation and diagnostics

`cara-clock-self-test` checks four-core budgets, fractional cycle accounting, peripheral event timing, transitions, disabled behavior, sustained overload, recovery, transient stalls and pacing. The state regression also runs New 3DS at 70% to check saved fractional timing and deterministic continuation.

Controlled benchmarks ignore the remembered adaptive preference. Set `CARA_ADAPTIVE_GUEST_CPU=1` explicitly to measure adaptive mode. Runtime and benchmark reports include `adaptive_guest_cpu` and `guest_cpu_percent`; frame-timing windows report their ending guest clock. Compare those values along with visible game behavior, rather than interpreting a higher display-refresh count alone as better gameplay.

## Adaptive Frame Skip

Performance mode enables **Adaptive Frame Skip** by default. The switch is available in emulation settings, including per-game settings. It suppresses repeated host presentation when the same display callback falls more than two display periods behind. The next display opportunity uses the latest completed image. The emulation still executes guest graphics commands, transfers and hardware timing.

The HUD shows host presentation FPS alongside emulation speed and guest CPU percentage. This FPS counts frames Cara submits for presentation. An application submission does not establish when the hardware display showed it. When adaptive guest CPU and Adaptive Frame Skip run together, the controller excludes measured host presentation work from decisions about the guest CPU budget.

Accuracy mode and profiling disable Adaptive Frame Skip. The benchmark, timing and capture flags disable it automatically. Launchers that attach an external profiler can set `CARA_PROFILE_NO_ADAPTIVE_PRESENTATION=1` explicitly. This setting leaves explicit guest-clock experiments and the existing capture path in effect. Runtime diagnostics expose `adaptive_frame_skip`, `adaptive_frames_skipped` and `host_presented_fps`.

### Native Metal

The Metal paths use the same overload policy as the iOS presentation code.
When a host update is coalesced, Metal still publishes pending draws, resolves
both active LCDs, commits the scanout command and tracks it through retirement.
A requested capture always submits a drawable. The policy works independently
of the CPU backend.

The iPad Metal integration follows the saved Performance profile and its
Adaptive Frame Skip switch. The private Mac Metal runner is also wired in.
It accepts `CARA_ADAPTIVE_FRAME_SKIP=1` on macOS 14 or later and uses the SDL
window's native display link. The bounded runner defaults to a presentation
for every refresh, and `CARA_PROFILE_NO_ADAPTIVE_PRESENTATION=1` overrides
the opt-in. Its terminal report records both presented and coalesced refreshes.

[Mac Metal patch](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-adaptive-frame-skip/mac-metal/adaptive-frame-skip-macos-metal.patch) ·
[iPad Metal patch](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-adaptive-frame-skip/adaptive-frame-skip-metal.patch)

The private M1 FastInterp build completed two 120-refresh Luigi smoke runs.
The profiling override submitted 120 presentations. The opt-in run submitted
118 and coalesced two, then produced a byte-identical terminal capture with
both LCDs. The original runner treated an intentional coalesce as a failed
run. Its return condition now accounts for submitted and coalesced refreshes.
These short runs validate the host path and override. They do not measure a
gameplay speed gain. The iPad Metal renderer and shell passed SDK syntax
checks. Full iPad app linking and device validation are pending.

[M1 smoke results](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-adaptive-frame-skip/mac-metal/mac-private-smoke-corrected/RESULT.json)
