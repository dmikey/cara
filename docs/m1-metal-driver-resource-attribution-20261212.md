# M1 Metal: resource creation and driver wiring

Status: a retained diagnostic, **not a newly accepted performance optimization**. Public OpenGL/GLES defaults are unchanged. The fresh Private byte-output and completion-policy reference experiments remain off. The runtime source is `cfbacd42`; subsequent changes on this branch are documentation only.

The earlier matched controls pointed to kernel/submission overhead rather than another large guest-interpreter saving. Changing fresh GPU byte outputs from Shared to Private did not reduce the measured warm CPU cost, allocation count or draw publications. Storage class alone did not resolve the driver work. [Private-output closure](m1-private-byte-accounting-20261212.md)

## What was actually captured

The private M1 replay used JIT, fixed guest clock 100%, native 1×, sound, speed cap 100% and frame skip off. It booted normally through the smoky title/introduction and Gadd lab. It was not the mansion gate traversal. The completed run matched all 3001 state/work rows, guest ticks, current-read and upload counts, files and four selected upper/lower LCD checkpoints against the retained Metal control. These are selected within-renderer comparisons; the known Metal-maroon/OpenGL-black lower-screen clear difference remains unresolved.

The trace used additional LCD captures every 200 refreshes. That changes host diagnostic work and prevents a claim of timing equivalence to older runs. Its actual recorded starting guest refresh is unknown. The 2800 anchor is present, but 2400 is absent. The attempted full 400-refresh profile therefore failed its coverage gate before CPU export. Subsequent analysis is explicitly a partial mechanism diagnostic, with no per-refresh normalization or paired OpenGL trace.

The first long recording exceeded its declared disk cap; its preserved clone could not export a valid template. A shorter recording completed the native replay but exceeded its saving deadline; its preserved clone lacked complete run data. The final, separately reviewed tooling attempt kept 15 seconds of acquisition and gave the recorder a separate, observed saving budget. It completed with the original disk/RSS limits. Neither earlier failed capture was relabelled as passing, and no further recording was needed for the results below.

## Actual event coverage

| Retained own-process data | Result |
| --- | ---: |
| Resource creation / destruction events |45,363 /45,363|
| Unambiguous application command buffers / encoders |25,970 /37,445|
| Encoders matched by their explicit command-buffer foreign key |37,445; no conflicts or unmatched rows|
| Driver Wire Memory events |35,815; all reported success|
| Driver Unwire Memory Request events |28,609|
| Kernel-resource bridge rows |0: unavailable in this capture|

All recorded resource creation events occurred on the emulation owner. All Wire events occurred on five submission-worker threads, with none on the owner. Unwire requests included owner-thread work. These observations locate different parts of the resource lifecycle; event counts do not measure their CPU cost.

Every Wire interval was contained in exactly one same-thread driver command-buffer interval and one driver encoder interval, with zero missing or ambiguous contexts. The encoder labels covering these events were compute-labelled 26,021, render-labelled 3,746, blit-labelled 6,046 and unresolved 2. These are **Wire-event counts in labelled contexts**, not shader execution time or GPU utilization.

The driver command contexts preserve useful display-transfer and texture-copy labels. They also contain generic command names that cannot yet be assigned to an application operation. The next useful question is which exact source operation creates the generic, frequently wiring command groups, while preserving unknown identities.

## Identity traps that the readers reject

Wire rows contain neither a usable resource ID nor connection UUID: all 35,815 use the sentinel value. No Prepare Resource rows were recorded. A missing bridge does not mean resources were not wired.

The installed Instruments model formats one driver encoder narrative using `metal-encoder-id`, but passes its **driver segment ID**, not the application encoder ID. An unexecuted reader draft that assumed these were interchangeable was preserved and corrected before execution. Driver segment values never join application encoder IDs. A command-buffer narrative can contain a genuine command-buffer ID, but the single such ID in this partial trace did not match the application table. Most driver contexts instead carry object labels. Unique interval containment provides context, not resource identity.

Reported resource sizes are also not identity keys. For example, 7,303 creation events at the immutable vertex-input buffer creation site reported 128KiB, while only one Wire event reported that size. The source already uses a Shared buffer-backed texture view and copies meaningful rows directly; it does not use a texture `replaceRegion` staging route. The driver stack includes suballocation machinery. The reported size must not be treated as the requested vertex payload, an independent physical allocation, resident bandwidth, or a resource-to-wire match.

## Source questions, not enabled fixes

Color acquisition already recovers an exact current RGBA8 texture from authority-held writers when layout, contiguous ownership, queue, producer status, resource identity and generation agree. Depth acquisition has a single resident attachment shortcut but otherwise imports bytes into a fresh depth texture. Retaining several old textures by guest address would be unsafe: CPU writes, fills, copies and format aliases can make their contents stale.

A depth-authority recovery path needs more than a matching writer and layout. Arbitrary binary32 depth is not invariant under 24-bit export/reimport: 0.5 becomes the next binary32 value after quantization and normalization. The current default D24 fragment generator constructs canonical guest-grid values, and imports/0-or-1 clears have related canonical paths. However, the existing depth-export proof does not certify every writer as canonical. Any future recovery must establish all relevant shader/cache/import/clear/resolution and stencil semantics, and preserve the original depth-validity, GPU error and transitive producer/predecessor checks. It cannot simply defer those checks to a later guest read.

The closed published-buffer pool, two-buffer depth **staging** pool and source-only residency-set proposal do not establish a measured multi-resident depth-attachment recovery result. They remain closed or unimplemented as documented; this investigation does not reactivate them or vary pool/cache sizes.

The remaining causal gap is precise: the trace now proves submission-worker wiring inside identifiable command contexts, but it does not connect a particular allocation object to those Wire events or assign the missing CPU milliseconds to one resource class. No optimization is promoted from counts alone. [Sanitized scalars and local-proof hashes](m1-metal-driver-resource-attribution-20261212-summary.json)
