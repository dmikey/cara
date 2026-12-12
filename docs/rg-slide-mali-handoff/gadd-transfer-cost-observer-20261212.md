# Gadd display-transfer cost observer

This research observer is default off. It measures host elapsed and emulation-thread CPU time around the original display-transfer operations. It does not change rendering, validation, draw order, error checks, guest GPU work, fences or completion policy.

The prior frame-120 owner metadata established five successful transfers with different formats/views or intervening writers. It did not establish a removable duplicate. The two preceding draw groups each contained 167 draws, including 62 lit draws. The last small unlit draw cannot describe the cost of the preceding group. Clock-free owner metadata also could not distinguish source lookup, revalidation/remap, driver blit and publication/watcher costs.

## Admission and output

The private `Debug.trace_gles_transfer_cost` option defaults to false and requires `Debug.trace_gles_owner_chain`. Existing fresh direct Fine replay, slot 1, remap-layout/origin admission remains required. Timing is limited to actual display-transfer request contexts at sampled refresh 120 on the verified native owner. Disabled scopes evaluate neither frame/PID/TID nor surface detail arguments; no host clocks run when disabled.

The existing fixed process-lifetime POD capture is reused. Owner seal/export still happens before renderer shutdown. Metadata-only output retains schema 1. Explicit timed output uses **schema 2**; consumers must reject unsupported versions. Overflow, malformed nesting, foreign owners, clock failures and partial unsupported edges remain visible. No live Surface or watcher is retained in diagnostic output.

Clock reads use checked `CLOCK_MONOTONIC` and `CLOCK_THREAD_CPUTIME_ID` conversion. A missing/failed/overflowed reading is unavailable, not zero CPU work. Child measured spans are subtracted from their parent’s inclusive span. Inclusive and nested intervals must not be added. Clock/serialization overhead still perturbs the run; these are diagnostic timings, not quiet performance results or GPU timings.

## Phase rows

Kind 10 values: scope ID, parent ID, display request ordinal, phase, clocks-valid, inclusive wall ns, inclusive thread-CPU ns, self wall ns, self thread-CPU ns, optional observed surface ID.

| Phase | Scope |
| --- | --- |
| 1 / 2 | Source / destination resolution; self excludes measured nested scopes |
| 3 | `ValidateSurface` |
| 4 / 5 / 6 | `CopySurface` / remap attempt / guest buffer load |
| 7 | Blit wrapper; self retains binding/check/restore residual |
| 8 | Destination ownership publication |
| 9 | Existing watcher traversal |
| 10 | Whole original display-transfer request |
| 11 | Surface creation |
| 12 | The original `glBlitFramebuffer` host call alone |

Kind 11 records an actually affected cached surface and the already-computed intersection in the original publication loop. Kind 12 counts visited weak entries, live watchers, actual valid-bit transitions to false, already-invalid live watchers, and expired entries in the **same** original traversal. There is no additional list traversal. The destination’s own pre-blit watcher traversal and publication’s overlapping watcher traversals are separately nested under their original callers.

Kind 13 records an actual watcher creation with the observed surface ID. Creation is not labeled a rebuild caused by a previous transfer: watcher lifetime/cause remains unknown. No object-layout changes, pointer-lifetime inference, resolver calls or watcher validity queries are added.

## Proof boundary

Source review and Android compilation are required before physical use. A newly built renderer receives its normal new engine fingerprint. Any physical replay must acquire a genuine matching save through normal boot and ordinary save-state UI; no old-header rewrite is permitted. Compare the same new save, exact settings, guest work, raw LCD bytes and metadata/ticks, guest files, tails and restoration against its control.

No optimization is enabled by this observer. Actual driver submission time can include inherited GPU backlog; host wall-minus-CPU alone does not prove GPU execution time or memory-bus saturation. Existing G57 timer-query quantization is a closed route for millisecond attribution and is not repeated here.
