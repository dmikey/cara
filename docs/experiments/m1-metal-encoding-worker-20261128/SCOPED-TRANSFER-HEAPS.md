# M1 scoped transfer heaps: actual correctness passed, timing pending

Private source43eb10a7197b6db5d8dc27d24dac385cbeb49387 follows observer-only44c2520. `CARA_METAL_TRANSFER_HEAPS=1` also requires `CARA_NATIVE_DIAGNOSTICS=1`; both are private-only and the new feature defaults OFF. Public GLES, installed apps, main, guest clocks/timers, sound, source shaders, all reference/actual vertex math, transfer kernels and required work remain unchanged.

## Safe allocation and scoped encoder permission

The allocator uses at most two 16 MiB automatic heaps on supported Apple GPUs, with shared storage and explicit tracked hazards. Each buffer remains distinct and nonaliasable. There is no makeAliasable, retainCount inference or repurposing of live resources. Original command/resource/writer ownership retains both buffers and their heaps until their original lifetimes end. Every requested byte is explicitly zeroed to preserve device-allocation semantics. Unsupported, oversized, fragmented or exhausted heap requests use the original device allocation; no guest work is capped or omitted.

Existing transfer encoders reject all heap buffers. The patch preserves those public signatures and their original rejection behavior. New overloads accept an opaque scope privately constructed only by the native lane's allocator. It retains the actual device and heap identities, and checks automatic type, device, shared/tracked/default-cache storage and nonaliasability for each operand. This is heap membership, not a literal issuance certificate, current-guest-byte proof or completion certificate. The original caller contract still requires disjoint backing allocations, current source bytes, source/queue dependencies and successful original error receipts.

The allow-list covers only BufferStart (copy/display/fill), resolved-row gathers, linear color-transfer buffers and the native gather prescan. ByteView layout is unchanged. Texture filters, WAW-padding guards and tiled-export canonical/scratch guards are unchanged. All bounds, alignment, source/destination distinction, retained command references, errors, authority operations and queue order remain. The original native Publish release-purity contract still holds: native heap buffers have no custom deallocator or callback and the temporary scopes do not enter validation receipts.

## Closed API and source gates

The earlier physical allocator component passed shared/tracked properties, full zeroing, distinct buffers, retained GPU blit, tail preservation, surviving-resource heap lifetime, invalid sizes and both oversized and exhausted fallback. Its successful run was not repeated. Source review corrected a diagnostic counter throw to saturating invalidity before any compile; diagnostic overflow never changes an allocation return.

A separate new actual-encoder component compiled the staged production transfer encoders and loaded the existing hash-bound Metal library. It passed valid direct-buffer controls for all five APIs, matching old entry points and new empty scopes, plus heap rejection for all applicable operands. Two negative compiles confirmed private scope construction and private allocator scope access. The linear-output fixture was strengthened with different sentinels before first compilation so output equality could not pass without writes. This component did not create a test-only production capability factory and did not claim authorized heap-positive gameplay.

The private engine build/signing/JIT audits passed. Both GPU Metal libraries remained byte-identical. Current-source readiness, all component/source gates, ROM/input schedule and binary identities were bound before releasing exactly one authorized real-lane replay.

## Actual Luigi replay

The one normal-boot 3,000-refresh M1 JIT replay used CLK 100%, all four timers, SDL sound, 1×, frame skip off, pacing/foreground QoS 33 and all previously accepted private fixes ON. Allocation census was diagnostic ON for closure. All selected same-renderer both-LCD pixels, state/ticks, workload and files matched frozen and latest controls exactly. Native exit0, owned group empty, no forced cleanup or shutdown sample. The terminal composite was visually inspected: the same ghost lab/vault scene and maroon lower panel. Existing cross-renderer upper-panel precision differences remain; this is not the mansion Gate/fog scene or whole-library verification.

All **84,574** guard-passing transfer requests, totaling **18,444,738,000 requested bytes**, used **one 16 MiB heap**. Direct allocation requests, contract declines and counter saturation were zero. This total closes exactly against the33-key allocation census. In the400-submit-refresh band, all11,558 requests/2,537,541,264 requested bytes were therefore heap-backed too. These are logical request volumes, not resident memory or bus bandwidth.

## Closed timing decision: keep OFF

The single reviewed GL / Metal heap OFF / ON / ON / OFF / GL bracket completed. Every case passed the selected correctness and clean-exit gates. The source-ready hash above remains bound; no cases were repeated or discarded.

| Case | Process CPU ms/refresh | p99 refresh ms | Task performance-core time fraction |
| --- | ---: | ---: | ---: |
| GL first | 16.180 | 17.700 | 99.27% |
| Metal OFF1 | 17.428 | 17.016 | 99.14% |
| Metal ON1 | 16.794 | 16.813 | 99.15% |
| Metal ON2 | 28.250 | 61.646 | 79.85% |
| Metal OFF2 | 17.515 | 17.031 | 99.06% |
| GL final | 16.412 | 17.222 | 99.12% |

ON1 alone looks promising, but ON2 failed the required repeat and tail criteria. Its worst refresh was 65.087 ms at refresh2466. Lower task performance-core residency accompanied the regression; these counters do not establish its cause or identify a specific thread. Closing controls recovered. The candidate therefore remains OFF in the private preset; existing accepted fixes remain ON. No automatic retry or performance win is claimed. Whole-process peak RSS varied in both backends and is not heap residency. All raw results and daemon observations are preserved locally. Public apps, main and defaults remain unchanged.
