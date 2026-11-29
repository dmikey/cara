# Worker frame identity correction

Source9fd0063 fixes a newly discovered issue in the private worker. ImmutableVertexTexture used VideoCore::GetCurrentFrame() for its per-frame input-cache hint. The backing g_current_frame is a producer-thread u32, not atomic. Calling that getter on the new encoding worker was unsynchronized and could also reset the ordinal hint using the producer's later frame. Original serial calls remain on the producer. Prior selected pixel/work passes do not establish thread safety.

The third typed-receipt bracket was stopped at the next preflight before its return control; no native child was then live. Its output remains incomplete and must not be called a completed bracket. Only its owned runner received TERM; user apps/services/devices untouched. Earlier full worker experiments are retained as historical CPU/pixel observations, not safe feature proofs.

The correction captures the existing u32 frame in Append on the owner lane. Async packets and typed receipts retain that scalar; synchronous borrowed/clear calls capture it by value. Every worker encoding path enters a thread-local frame scope. The upload cache obtains the captured frame; a worker with no scope throws before invoking any global getter. Serial calls still use their original getter. This does not advance a clock, change guest ticks, or change the cache's exact byte validation. Reset/wrap handling remains original. Worker cleanup clears its scope/requirement within its autorelease pool.

The actual new helper CPU test passed frame0/1/UINT_MAX/reset0/2706, nested restoration, worker missing-context rejection before fallback, unchanged producer fallback, queue order and thread-local cleanup. It is context semantics, not GPU or performance proof. The corrected Metal and GL builds/audits passed. A new source-ready/release and fresh GL/serial/corrected/corrected/serial/GL sequence are used for native verification; no old case is resumed or retried.

The typed receipt keeps the full original producer Valid function byte-exact. Its private constructor is only reachable from the group after validation and ownership/alias admission. The worker still checks dynamic command status, retained references and pair-device/open-pass compatibility. The original grouped encoder body is exact after normalizing only the validation argument; no deferred compute, isolated-blend pass or reference/quaternion work is bypassed. A discarded source-only draft that used the direct low-level encoder is preserved and never compiled or ran. A new move-helper compile caught initializer-list reset requiring copy assignment; the corrected empty-vector move reset passed65 moves/zero copies and FIFO/cleanup/rejected-admission checks.

## Corrected runtime result

All six fresh cases passed full selected state/work/files and four same-renderer both-LCD pixel checks, native0/reaped/groupempty/cleanup[]. Both corrected workers encoded1536614 draws using296464 queue jobs, with errors0/cancelled0/live0. No missing-context rejection occurred. This validates the new frame handoff in the selected workload; it does not establish all-game/thread-sanitizer proof.

| ms/refresh | GL first | Serial1 | Frame-safe worker1 | Worker2 | Serial2 | GL final |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |

| Mean | 16.60762 | 16.66540 | 16.66545 | 16.66520 | 16.66569 | 16.60756 |
| p99 | 17.64954 | 17.08579 | 17.03146 | 16.95133 | 16.94888 | 17.98763 |
| Worst | 17.94337 | 20.59483 | 20.39279 | 20.32508 | 20.42642 | 18.39554 |
| Worst rolling120 | 16.67699 | 16.70051 | 16.73287 | 16.69746 | 16.70006 | 16.67734 |
| Owner CPU | 8.92588 | 13.70909 | 12.75954 | 12.76358 | 13.64899 | 8.92938 |
| Process CPU | 15.88542 | 17.87681 | 19.76658 | 19.74676 | 17.86103 | 15.93775 |

The frame race is corrected, but this is not a performance win. Worker process CPU19.7666/19.7468ms exceeds serial17.8768/17.8610ms by at least1.86995ms; serial drift0.01578ms. Worker remains defaultOFF. Pacing and both row fixes remainON. Current next isolated experiment is first-free snapshot-pool selection under the same retained ownership checks; not a cache-size or queue-depth sweep.

An actual TexturedMetalDraw ARC move probe compiled with the engine's original SDK/includes/optimization/ARC flags and completed in a CPU-only child, no GPU device. It observed source_color_live0, source_cpp_owner_live0, destination_color_matches1. Thus the actual default move does transfer Objective-C strong resources; do not attribute remaining regression to hidden ARC copies merely from the generic C++ move test.
