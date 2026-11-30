# Minimal published-backing lifecycle: independent source review

SOURCE ONLY. Neither helper nor tests have been compiled, imported or executed. Root owns actual engine integration. `lifecycle_model.h` is a portable synthetic ownership model with synthetic command numbers/certificates, not actual Metal or production Poll. It does not implement a physical pool or demonstrate performance.

## Finite engine proposal

The lane owns a fixed-slot, noncopyable pool. Only CopyTexture and TransferDisplay RAW output allocations can opt in, default OFF; every other allocation follows the original path. Shared/tracked/nonheap/nonaliasable buffers keep identical fresh-buffer zero semantics for the full requested extent. Bound occupied backing and poisoned backing together; use allocatedSize, not requested length. Bound registry entries and retained graph metadata independently. No new wait, work omission, cache suppression or timing change. If no safe matching slot exists, use the exact original fresh-allocation/error path.

Each acquired generation has a nonrecycled checked serial and a logical token. The pool stores lifecycle state separately. The local producer, TextureCopyBatch destination record, every published writer/partial stripe, independently copied CPU exporter, enhanced_lcd and RawCopyObservationSnapshot retain explicit logical leases. Either one shared logical token with custom last-token destruction/atomic release signal (model here), or explicit checked atomic holder accounting can implement this. Neither use_count nor retainCount is an oracle. Pool destruction must not leave a token destructor referencing freed pool storage: release state is independently owned. No CPU mutation is permitted after the output is published.

Register every pooled source/destination with its exact RETAINED MTLCommandBuffer before first encoder binding. Producer registration at allocation occurs before encoding. It must stay unresolved until all original predecessor/validation/synchronous-success obligations have been attached. Registration is not a completion certificate. A registration for an uncommitted batch cannot expire just because local C++ variables disappear. No final-status polling of uncommitted command is allowed.

Same-command deduplication is safe only if that command's registration aggregates the UNION of all original obligations (including validations attached after encoding). Do not finalize the first narrow proof and silently ignore later obligations on the same command. Never treat committed or completed command status alone as successful generation completion. Error and original validation checks remain observable. A sticky failed/unknown-abandon/overflow generation is nonreusable; original error reporting and original GPU work continue.

No ByteView ABI change is required for the current finite call graph IF ResolveBytes registers every raw return/gather source against the same passed command, and every caller binds only that command. Current immediate callers inspected: CopyTexture1448 with batch command; display1835/1897/1961; decode2302; LCD2415; color2505; depth2662. Fused color/depth imports preserve that command. Any later alternate-command consumption requires a new registration, not reuse of the first ticket. Row gather Copy/plan structures strip metadata, so register before raw sources are inserted; two-owner retile1806/1807 bypasses ResolveBytes and registers both. This is a finite proof obligation for the source diff, not an eternal invariant.

Enhanced LCD can retain its logical token, preventing physical reuse while its buffer pointer remains a cache identity. This avoids changing the current pointer test, at the cost of occupied pool slots until eviction. RawCopyObservationSnapshot likewise retains tokens through callbacks/flush/Analyze to preserve identity. Both are mandatory, not optional diagnostics. Unpooled fresh paths may carry empty tokens.

Reclaim requires logical release AND every registered producer/consumer terminal-success under original exact-command validation/predecessor/error obligations. No queued/in-flight/committed-only inference. A completed generation may drop retained completed command graphs only after those obligations certify success; poisoned/pending graphs are not counted as bounded merely by a backing-byte cap. Unknown abandon quarantines permanently; an explicit proof that an unsubmitted command cannot escape or commit may be separately reviewed later.

## Synthetic test coverage staged, unrun

The model test checks OFF, uninitialized span rejection, producer/consumer separation, copied exporter lifetime including off-owner-thread last release, cache/view holders, new generation identity, stale-generation observation, pending command, incomplete validation/predecessors, three original failure categories, registration exhaustion, unknown abandon, missing producer registration and invalid command identity. It does not emulate guest rendering and does not benchmark.

The model has bounded tickets per generation and checked serial increment. It deliberately does not own buffers or total memory accounting. Integration must supply exact retained command handles, actual proof union/finalization, physical slot budgets and fallback behavior. Synthetic certificates cannot establish those facts.

## Required additional actual component vectors before gameplay

* Actual buffer initialized to nonzero sentinel, consume on real command, hold consumer pending, prove no CPU overwrite/reuse while writer/exporter/cache/consumer references remain.
* Partial stripe overwrite with surviving authority writer; copied exporter after authority replacement; exporter released on another thread without use-after-free on pool shutdown.
* Two consumers, both completion orders; producer completes first; all original proof checks independently pending/failed; same-command late proof attachment.
* Enhanced LCD and RawCopyObserver same-buffer guest-address ABA attempt while a prior cache/snapshot exists: slot must stay pinned; after release new checked generation must not validate an old ticket.
* Registry capacity exhaustion before bind: quarantine, continue original work, future fresh fallback. Poisoned backing still occupies fixed budget. No replacement leaking bounded own storage.
* Uncommitted abandon and original error-path cleanup, original queue drain; no assumption from NotEnqueued alone. Full requested zero including unwritten row padding, repeated sizes, wrong queue/device, nil allocations.
* Real production headers/typecheck and actual production receipt/predecessor contract source proof; synthetic adapters must remain explicitly synthetic. One independently reviewed bounded component run, then authentic engine build and full unchanged workload/correctness gates.

Counters must positively prove whole-process acquisitions, new backing bytes, reuse, zeros, logical/ticket highwater, declines/exhaustion, poison/overflow. Report own backing versus retained resource-graph limits honestly. ROI timing cannot be called ROI-local activation without independent phase evidence. Keep the rejected depth-pool route closed; this is a distinct published-generation architecture, not its size variant.
