# M1 upload-page wait trace and disjoint range packing

Private research, default OFF. No public app/default change. Earlier combined
capture and Shared comparison-backing experiments remain closed OFF.

One new diagnostic trace of the existing captured+Shared path passed all3001
ledger/work states, current-read totals, persistent files and selected both LCDs
against the retained same-renderer control. In2401–2800 it observed6376 leases,
455443584 used bytes (about71KiB/command), peak94528 bytes,1594 commands at most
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
