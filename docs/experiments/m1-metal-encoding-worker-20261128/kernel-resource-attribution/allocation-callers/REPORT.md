# M1 AllocateBytes outer callers

A separate bounded analysis of the retained kernel trace resolves the outer native callers behind all83 AllocateBytes kernel-bearing samples. It reuses the exact frozen PID, refresh2400–2800 signposts and genuine kernel/native binary predicates. Its total Running/kernel counts and allocation sample/weight totals reconcile with the earlier report. No new recording or emulator execution occurred.

| Observed native chain after AllocateBytes | Samples |
| --- | ---: |
| TransferDisplay | 35 |
| CopyTexture | 31 |
| ResolveBytes → TransferDisplay | 7 |
| ResolveBytes → AcquireTiledDepthStencil | 7 |
| ResolveBytes → Present | 3 |
| **Total** | **83** |

The largest observed family is published display-transfer and texture-copy output,66samples. These backings can remain authoritative beyond their producer's completion and cannot use a producer-completion-only pool. Temporary staging in depth import has7observed samples and is a narrower source-lifetime review target. The earlier color-import staging proposal has no observed AllocateBytes kernel sample in this trace; this does not prove that the path never allocates, but it does not support making that proposal the first runtime experiment.

Samples are not allocation counts, exact coverage or recoverable CPU durations. Inlining and timer sampling limit attribution. No resource-identity or mapping-causality claim follows. Existing heap experiments remain closed; no buffer pool, changed default or measured improvement has been introduced.

One child exited0 with an empty process group and no forced cleanup:1.856seconds, four host checks. Evidence is in ALLOCATION-CALLERS.json, ROOT-SOURCE-REVIEW.json and attempt-1/callers.json. The original attribution remains unchanged.
