# Published-output generation leases: next source contract

Status: SOURCE ONLY, no implementation, build, Metal probe, capture or replay. Private source 680a138218fe532a0ef110e50c23a47b98ea84a7. The depth scratch pool is closed OFF after correctness passed but performance failed; residency remains a separate unresolved teardown design. This proposal does not enable either route.

## Evidence and smallest next step

Retained allocation-caller attribution observed 35 AllocateBytes kernel samples under TransferDisplay and 31 under CopyTexture. Those 66 samples justify a source investigation, not a saved-time prediction or exhaustive resource census. The smallest viable change is to introduce an explicit immutable generation token through EXISTING fresh allocations first, with reuse still disabled. Do not initially add a pool. This isolates whether every authority/export/encoding/cache edge carries ownership before allowing physical reuse.

A generation token identifies one immutable logical byte image, independent of the MTLBuffer address. It retains backing, exact device/queue, original producer/validation/predecessor obligations, a checked nonrecycled serial, and explicit logical/CPU/command-use registrations. Generation count overflow fails admission to pooling; it never wraps. No ARC retainCount or shared_ptr use_count oracle.

## Complete RawGuestBuffer call inventory in current renderer source

Only lane.mm calls this accessor; surface_writer.h:218 is its definition. Numbers below are lane.mm lines at the revision above.

* 174 and 179: full-depth-fill eligibility/backing identity. Exclude fill allocations from initial policy; no fill pooling or changed identity.
* 778–782: source capability/device/tracked/range validation; 816: RawProof snapshot; 912 and 929: direct ResolveBytes views; 990: collected gather/blit sources; 1008: raw-source eligibility; 1058: original post-resolution identity recheck. Every returned/gathered raw view must carry its generation token. Keep ALL existing validation and post-checks.
* 1734–1738: two-owner source checks; 1749/1765: identity/length decisions; 1806–1807: direct compute buffer bindings. Both generations must register the exact command before either bind. These reads bypass ByteView.
* 2409: enhanced_lcd pointer identity test. A reused backing at the same address would produce ABA; compare a nonrecycled generation stamp in addition to original guest-address/format/size checks, or retain the old logical lease so the slot cannot be reused. Pointer equality alone is insufficient.
* 3092: ExportFlushBytes raw-buffer branch selects exact ExportGuestBytes, rather than coalesced texture readback. It requires the writer/exporter logical lease through the complete CPU read.

## Other raw escapes and consumers

PrepareBytePublications at255 creates the writer and a [buffer, bytes] exporter closure at263–272. Both must retain the SAME generation independently; a copied exporter may outlive its originating local writer. Partial stripes share that token through authority references. Preserve all export status/predecessor/validation checks and CPU memory access order.

ResolveBytes calls are CopyTexture1448; display1835/1897/1961; sampled decode2302; LCD2415; tiled color2505; depth2662. No pooled view may silently become an empty-lease aggregate at one of these call sites. Gather Copy structs and PlanTwoSourceCopyRows lose source metadata today; preserve per-generation command registrations before reducing to raw runs. Row gather EncodeResolvedByteRows at1130 and blits at1154–1158 bind id<MTLBuffer> directly. Keep original GPU kernels and copies.

transfers.h:14 ByteView currently contains raw buffer/range/offset only. Add an optional token to a new lease-bearing view, not a bare exposed mutable buffer. Transfer encoders use source/destination in transfers.mm:80–81 (blit),101–102 (copy compute),139–140 (raw row compute), and264 (fill destination). LCD EncodeLinearScanout in lcd_compose.mm:25–74 binds source input before creating an independent decoded private texture. Register that input command; previous_lcd then owns derived texture rather than an aliased source buffer in this route. Audit alternate scanout routes before enabling them.

CopyTexture destination1424 must receive a generation token; batch copy record1476 and deferred publication2838 keep destination plus all source command-use tickets alive even before submission. Immediate publication1492 and TransferDisplay publish paths keep the same token. RawCopyObservationSnapshot232 retains buffers across a flush; add generation snapshots/leases so enabled diagnostics retain their identity meaning. enhanced_lcd insertion1640 must store the new identity when generated, not infer it later.

Resource()/Exporter() escape inventory: lane835/867/872/1011/1028/1190. Resource callers here distinguish texture export; the depth exporter inspects its exact original proof. Exclude texture/depth resource pools from the first policy, but do not erase these original type/proof checks. A raw-buffer writer's general Resource accessor must still expose an ownership-carrying view rather than become an untracked escape.

## Command and reclaim contract

A RegisterUse(command, generation) operation succeeds BEFORE the first encoder bind and keeps a per-command ticket for every distinct generation until original submission retirement. Store the ticket for uncommitted batches too. Track producer AND all later consumers; producer completion alone does not grant reuse. Owner-thread registration avoids new locks in the normal path; do not assume samequeue FIFO closes host references.

Retirement uses existing command terminal/error, original validation and predecessor obligations. Failure poisons that generation and retains original error reporting. Unknown/unproven abandonment quarantines; NotEnqueued alone does not prove a command cannot later escape/commit. After verified terminal success, no CPU/logical holder, and no outstanding command-use tickets, an explicit terminal certificate may permit a future pool to reuse. No added wait to force availability.

Before registration limits overflow, mark the affected pooled slot permanently nonreusable and continue original valid GPU work. Do not drop a registry entry and then reuse. Bound own backing, outstanding registry entries, pending generations and retained graph accounting separately; no numeric capacity chosen from the sparse sample count. Preserve fresh full-requested-zero semantics, padding, source/destination nonaliasing and all tracked binds/hazards.

## Exact blockers before pooling

No current API carries a token through all these edges; no consumer registry or checked nonrecycled enhanced-LCD identity exists. Retained caller samples do not distinguish which display subvariant/topology has a short enough authority lifetime. Authority partial-overwrite/export lifetime and multiple queued consumers require source-reviewed tests before pooling: alias stripes, copied CPU exporter after writer replacement, two consumers with different completion order, uncommitted abandon, original validation failure, and enhanced-LCD ABA. Fresh-allocation token plumbing is the next reviewable step; it is not yet safe to stage reuse implementation or runtime.

## Residency is distinct and blocked

ResetNativeMetalUploadCachesForThread (upload.mm465) is invoked only in draw_group.mm244 worker shutdown. Lane Abort418 calls group.Abort BEFORE submissions.Abort426, so that reset cannot certify all lane submissions drained. Immutable cache is TLS/device-keyed, no queue association; eviction/device replacement/thread exit cannot alone certify residency end. A separate lane-owned anchor could end only AFTER submission abort/drain, provided all using queues are explicitly registered and completed. Keep every tracked encoder binding/useResource; no residency implementation/probe is authorized by this contract.
