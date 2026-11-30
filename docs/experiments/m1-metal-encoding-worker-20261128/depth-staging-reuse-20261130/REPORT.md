# M1 depth-staging reuse: correctness pass, performance not accepted

Keep the candidate OFF. The private engine reused two actual Metal buffers5685times per ON run, but both ON CPU observations exceeded the faster OFF control. The first OFF was much slower than the second. Averaging that control drift into a headline gain would be misleading. No repeat or pool-size sweep is planned.

One reviewed six-case bracket ran JIT at100% guest CPU, native resolution, sound on, all guest timers, frame skip off, speed cap100%, accepted pacing/import/publication fixes and effective QoS33 on both renderers. Each normal boot ran3000refreshes with the same existing inputs; the scored window was2400..2800. The scene is the Gadd lab-intro cinematic with friendly ghosts and a uniform lower screen, not settled dialogue or the mansion gate.

## Actual observations

CPU values are milliseconds per guest refresh; process CPU includes all threads and can exceed elapsed frame time.

| Case | Process CPU | Owner CPU | Frame p99 | Worst frame | P-core fraction |
| --- | ---: | ---: | ---: | ---: | ---: |
| gl-first | 19.516 | 10.521 | 41.360 | 57.573 | 95.7% |
| metal-off-1 | 23.848 | 17.226 | 29.549 | 40.856 | 87.5% |
| metal-on-1 | 18.433 | 13.893 | 19.969 | 20.701 | 98.5% |
| metal-on-2 | 18.804 | 14.148 | 23.106 | 28.056 | 97.9% |
| metal-off-2 | 18.200 | 13.760 | 21.974 | 27.376 | 98.9% |
| gl-final | 16.890 | 9.391 | 17.225 | 18.303 | 98.9% |

The conservative ON-vs-OFF CPU margin was **-0.60418ms**, against repeat drift of **5.6476975ms**. OpenGL controls also drifted, from19.5164 to16.8902ms. P-core residency varied, but these counters do not establish the cause. The later Metal OFF/OpenGL observations differ by1.3098725ms; that descriptive pair is not a new beyond-drift performance result. No Metal-over-OpenGL win was established.

Each ON reported5687requests, two new nonheap shared/tracked backings,5685reuses,622592bytes of own backing,1747046400explicitly zeroed bytes, no exhaustion/decline/poison/overflow. This proves wholeprocess activation, not ROI-local reuse. The backing highwater excludes retained command resource graphs and is not an aggregate RSS bound.

## Correctness and closure

All six cases exited0 with empty owned groups and no forced cleanup; Metal shutdown watchers did not sample or intervene. Selected same-renderer LCD pixels at800/1600/2400/3000, complete observed guest state/ticks/work and guest SDMC files matched frozen controls. Existing cross-renderer pixel differences remain; do not call these outputs cross-renderer pixel-identical. The actual OpenGL and Metal ON terminal images were also visually reviewed: both panels match the expected cinematic. Original installed-data inventories matched before/after:96entries,16721887regular bytes across two deduplicated roots, with no ROM-byte exclusions. No public app/default changed.

Before integration, one real-production-header typecheck and one compiled component passed OFF/ON lifecycle cases using real Metal buffers/blits and explicitly synthetic dependency controls. That fixture did not execute production Poll. The actual engine build subsequently used the unchanged real receipt/predecessor code; full replay tested the integrated path. Private source680a138 adds exactly three files/edits to parentd9458 and has a genuine new fingerprint. GPU libraries were byte-identical; CPU JIT remained on and shader JIT off. No old state was loaded or relabeled, and no new seed was acquired. Existing original products were archived before building.

A pre-native runner import-path issue was caught and repaired with a single explicit path insertion. Its source and READY were preserved; no native case was retried.

## What remains

The retained kernel caller analysis attributes most sampled AllocateBytes callers to published display-transfer and texture-copy outputs. Those outputs require immutable generation leases through guest authority, CPU exporters and every GPU consumer. Producer completion alone is unsafe. A further source review identified a buffer-identity ABA risk in enhanced LCD caching and direct-retile consumers outside ByteView. These contracts must be resolved before a broader pool; no such implementation or runtime result exists.

Explicit Metal residency for a bounded immutable working set is a separate source investigation. It must preserve ordinary bindings/hazards and prove teardown/memory ownership; no API probe or benefit is claimed.

Evidence: DECISION.json, ACTUAL-MATRIX-REVIEW.json and a sanitized actual summary. Raw replays, screenshots, original user-data manifests and ROM/cache data remain private.
