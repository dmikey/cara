# M1 upload-page wait trace and disjoint range packing

Private research: main-window CPU PASS, full tail gate FAIL; default OFF. No public app/default change. Earlier combined
capture and Shared comparison-backing experiments remain closed OFF.

One new diagnostic trace of the existing captured+Shared path passed all3001
ledger/work states, current-read totals, persistent files and selected both LCDs
against the retained same-renderer control. In2401–2800 it observed6376 leases,
455443584 used bytes (about69.76KiB/command), peak94528 bytes,1594 commands at most
64KiB. The original native page is2MiB. No upload wait occurred in that trace;
the prior18.9ms sampled wait was not reproduced and is not assigned a shader or
GPU stage. No retry, forced driver slowdown or0–0 gain claim.

The original policy used THREE pages, not eight: the eight-page option was absent
in the retained environments. Each command exclusively occupied an entire page
until completion despite the much smaller payload. This is a demonstrated lease
utilization problem, not yet a demonstrated game speedup or complete explanation
of the earlier tail.

CARA_METAL_PACK_UPLOAD_RANGES=1 appends disjoint command ranges to those SAME three
buffers (or the original optional eight), with4KiB command boundaries. Each page
retains up to16 committed readers. Every reader's completion/error is checked;
reset requires all readers to finish successfully. Multiple pages may serve one
command. Cancel restores only its uncommitted ranges; externally committed
commands fault. Original command/draw/submission ordering, queue limits, vertex
work, shaders, guest memory ownership and validation remain. True bounded-pool
exhaustion still waits; no resources are overwritten early. Runtime adds no
thread, timer, guest clock, buffer budget increase or new fallback draw.

New actual Apple M1 ASan/UBSan+Metal validation component PASS: pending GPU event
readers sharing disjoint ranges, original CPU bytes preserved, cancellation,
multi-page uploads, exact three-buffer exhaustion and required wait, recycling,
invalid reserve and external-commit fault guards. Eight exact blit readbacks.
The fixture has a bounded event-release jthread and synthetic frame selector,
never linked into the emulator; it performs no game draw.

After the component, only opt-in trace counters for actual shared appends/packed
waits and the class comment changed. Those changes do not change the allocation
or reader algorithm. Engine/game correctness and quiet timing remain pending.
Both Metal controls in the coming packing comparison keep earlier unproven
SINGLE_PASS_VERTEX and CAPTURE_SHARED_SHADOW OFF. Only packing toggles. Use JIT,
guestCPU100/all4timers,sound,1x,pacing100,frame skip OFF. Check both screens,
current reads, required work, files, all owned jobs reaped, total CPU/wall/tails
and queue plus arena waits. Never sum overlapping scopes or claim win from only
moving wait sites.

Local receipts: outputs/cara-m1-upload-waits-20261209, including original failed
or prebuild drafts, focused component, and exact-source gates. Earlier work and
proof products remain retained separately.

## Actual M1 engine result: CPU win, late tail blocks default activation

Exact measured source `2191a3d7e9aedc33fec2b8f9d562e5f142674553` built cleanly
with JIT. OFF/ON correctness PASS:3114508 current read ranges and21441703910
bytes,43435 vertex/index texture uploads and94568960 payload bytes, all3001
ledger states/work records, persistent bytes and both LCD captures at800/1600/
2400/3000 exact. Both submitted6376 draw commands in2401–2800. Packed ON recorded
5221 actual appends beside pending readers. Reserved cursor spans including
padding rose456417664→466468800B; this is not extra source data copied. Peak
per-command cursor span94528→98048B. No arena waits in this diagnostic pair;
no0–0 wait-gain claim. Earlier first trace averaged69.76KiB/command, not71KiB.

One G1/O1/S1/S2/O2/G2 bracket then ran at JIT,guestCPU100,all4timers,SDLsound,
1x,pacing100,frame skip OFF, with trace/oracle/API-layer diagnostics disabled.
Prior SINGLE_PASS_VERTEX and CAPTURE_SHARED_SHADOW were OFF in both Metal arms.
Only packing toggled. Local shader caches fresh per case; driver warmth unknown.
Normal boot title/intro/Gadd, not full mansion Gate traversal.

Main window2401–2800 (400 refreshes), milliseconds per refresh:

| Case | Process CPU | Owner CPU | Mean | p99 | Worst | Slowest120 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| G1 | 25.536 | 12.291 | 25.627 | 201.540 | 339.298 | 34.936 |
| O1 | 21.021 | 15.413 | 18.053 | 26.364 | 34.571 | 19.112 |
| S1 | 19.722 | 14.632 | 17.281 | 20.084 | 21.087 | 17.502 |
| S2 | 19.121 | 14.328 | 17.149 | 19.489 | 20.598 | 17.374 |
| O2 | 21.515 | 15.872 | 20.001 | 26.084 | 28.928 | 20.234 |
| G2 | 16.586 | 9.239 | 16.606 | 17.161 | 23.277 | 16.721 |

Both ON processCPU values beat both OFF controls; closest margin1.300ms versus
OFF drift0.494ms. This is a measured main-window CPU improvement, not a universal
speed claim. Native launch-to-reap seconds in bracket order:66.102/61.424/58.166/
55.771/59.818/60.197. Lifetime CPU seconds:56.177/67.089/60.104/55.823/60.169/
51.832. Native wall narrowly supplied complementary beyond-drift support; lifetime
CPU did not. CPU/wall/queue/GPU scopes overlap and are never added. OpenGL G1
was disturbed and G2 was faster (16.606ms mean versus packed17.149–17.281ms);
this does not establish Metal beating OpenGL.

Complete adaptive-policy windows inside the main window covered O1:240 samples,
S1/S2/O2:360 samples. Queue-capacity means were0 in these samples. Upload-arena
means(ms per accepted sample) were O1:0.0221645, S1:0, S2:0, O2:0.2556223.
These are already per-sample means, not cumulative counts. Coverage differs; do
not extrapolate or subtract unmatched windows. No measured main-window wait shift
into queue capacity is visible, but this is not an all-GPU-waits claim. End-to-end
wall, lifetime CPU, late frames and whole-run tails remain part of the gate.

Full performance gate FAIL: late-window worst at refresh2857 was392.690ms inS1
versus256.658/259.770ms OFF; S2 was237.822ms. S1 owner-thread CPU at that exact
frame was379.768ms, processCPU405.064ms (overlapping scopes). The120-sample policy
window containing it had queue/arena means0, excluding a measurable arena/capacity
wait as its dominant cause. This does not exclude other driver waits or identify
a shader. Logs show nearby new-pipeline activity without an exact refresh/source
binding, so do not assign causal shader identity. In the same frame OpenGL took
1163.895/1125.180ms elapsed but only13.598/12.405ms ownerCPU; that difference
does not turn the failed Metal late-tail guard into a pass.

Both screens byte-exact within renderer, required work exact,0 skipped/0 software
vertex draws, original apps/data unchanged. Cross-renderer baseline color differences
remain; no exact cross-renderer pixel claim. All six natives exited0/reaped unforced,
owned groups empty. Exact products, source, scripts and all receipts retained.

Decision: retain private CPU-win candidate, public/default OFF. No repeat bracket
or promotion to public settings. Next profiling target is CPU work at2857, not
silently increasing buffer/queue counts or dropping completion checks. `FINAL-GATE.json`
binds component, source, correctness, timing, wait and late-frame reviews.
