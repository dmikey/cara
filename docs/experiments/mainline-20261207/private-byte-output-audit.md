# Fresh Private GPU byte outputs: viable narrow source route, implementation on hold

A fully GPU-written, fresh Private output is a distinct candidate from the closed heap/pool/reuse routes. It would retain a new immutable backing for each generation through the same authority/writer/consumer lifetimes. It would neither overwrite an older published allocation nor need an early recycle decision. Start with a full dense Display output, such as the RGB565 destination, after the current combined-submit experiment is isolated and closed. Do not change the active composite or change global AllocateBytes behavior.

## Existing GPU consumers are mostly compatible already

| Path | Source finding |
|---|---|
| MetalTransfer BufferStart / copy / fill | Rejects heap, untracked, memoryless, wrong device, bad ranges and alignment. It does not require Shared or contents. A fresh Private+Tracked nonheap buffer fits the storage checks. |
| ResolveBytes one-owner raw path | Checks exact authority interval, queue/device, tracked buffer, length/alignment and Complete-or-tracked producer. It does not dereference contents before returning the raw ByteView. This can preserve a Private authoritative lease for a later GPU consumer. |
| Native LCD linear decode | Binds the source buffer into a compute encoder and writes a Private texture. It checks device/range/size, without contents or a Shared requirement. Presentation therefore need not force CPU staging merely because the guest representation is bytes. |
| Texture/depth GPU decode | The inspected encoder source has no contents or Shared-storage check. The caller's existing source/current-byte/queue validation remains necessary. |

## Concrete Shared assumptions that must remain explicit

`AllocateBytes` is Shared+Tracked today and serves several different purposes. `PrepareBytePublications` installs an exporter that directly memcpy's buffer.contents. The current combined RGB565 output also has a Shared check and its own contents-based dense exporter. Both would fail for Private bytes; an allocator flag change alone is incorrect.

ResolveBytes' mixed-owner/RAM-gap path allocates Shared staging, obtains contents, invokes RAM callbacks into exact gaps, and encodes ordered GPU copies for other segments. Keep that CPU assembly path Shared. Likewise keep CPU error/check buffers and requested capture readbacks Shared. Their required validation work must remain.

The separate EncodeLinearColorTransfer function explicitly requires a Shared guest byte destination. The existing copy-padding admission also explicitly checks Shared and can assemble old RAM bytes via contents. Leave those routes unchanged initially. A Private output must cover every published byte; unknown holes, stripes, old padding, CPU-written assembly or unsupported formats stay on the old path. No missing initialization may be disguised as a GPU-only optimization.

## Necessary new typed byte exporter

A Private authoritative byte lease needs a closed factory that retains the exact buffer, guest interval, generation, owner command/queue, predecessors and receipt. The existing MetalSurfaceWriter storage itself does not require Shared; its coverage/status/proof rules can remain unchanged. Raw GPU consumers may use its buffer only through their original exact current-owner and Complete-or-tracked-producer checks.

On an actual CPU read/export, preserve Covers and ValidateProducerCompletion first, including all predecessor and shader receipts. Then copy the requested bytes (or a correctly bounded aligned enclosing range) from the Private buffer into a NEW Shared scratch allocation on the owning queue, commit, wait for and validate that readback command, and memcpy only the requested output span. Arbitrary byte subranges/partial pixels and API copy-alignment rules must remain correct. A failed authoritative readback must not silently fall back to stale guest RAM. No permanent CPU mirror, pool or cross-generation overwrite is required for this first design.

That path adds work at real CPU reads, so retained ReadGuest copy-flush0 cannot justify omitting it or assuming later scenes/saves never read these bytes. Its allocation/callback/error/lifetime behavior needs review and failure tests. Save/load, explicit guest reads, partial spans, aliases, invalidation and both screens must eventually be checked against the control before promotion. The new factory must not accept arbitrary opaque callback replacement or globally declare an unsubmitted writer valid.

## Why this is different, and what remains unmeasured

Closed depth staging/published-output pools achieved real reuse without an accepted CPU-time win. Their lease registries/consumer retirement are not revived here. This candidate keeps the allocation count and original strong ownership but changes the CPU accessibility of fresh GPU-authored backing. The earlier residency experiment is also separate. No heap, pool, sizing sweep, reuse flag or timed recycle is proposed.

The retained audit found AllocateBytes/IOMMU/wiring stack samples, but could not join them to exact resources or elapsed cost. Shared-to-Private may reduce CPU mapping work, leave allocation/submission cost unchanged, or add costly readbacks. Neither UMA nor Private guarantees an improvement. Cumulative requested bytes are not resident bytes or physical bandwidth. The first future measurement must count eligible full GPU outputs and actual readback demands and compare total CPU/frame tails, GPU waits and resource creation/submission together. Do not report a VM/IOMMU saving without that evidence.

Status: source-only HOLD pending closed typed exporter design and producer/consumer/failure proof. No implementation, allocation, GPU context, compiler, fixture, runtime or new timing analysis was performed; no active feature or old flag changed.
