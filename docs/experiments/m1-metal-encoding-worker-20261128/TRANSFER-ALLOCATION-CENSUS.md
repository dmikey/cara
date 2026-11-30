# M1 transfer allocation census

A new source-reviewed, default-off observer counts guard-passing AllocateBytes requests by callsite, requested length and current guest-frame band. The fixed256-key table has explicit overflow/saturation failures and no per-event clock, allocation, log or resource retention. Failed allocation attempts are counted separately; early invalid-range returns remain uncounted. The disabled path has fixed inline initialization and a branch, not zero host overhead.

The actual counter-header component passed one compile and one run, checking frame bands, keys, capacity and integer overflow. One private Metal/GL build passed signing/source/JIT audits, creating observer-only source44c2520. The previous6f67539 binaries were archived before rebuilding. No public source, app, default or mobile device changed. The new fingerprint was normal-booted; no state was imported or relabeled.

One M1 JIT replay atCLK100,1x,sound,frame skip off,pacing/fixedforeground33 and all accepted private fixes ON passed selected same-renderer both LCDs/state/ticks/work/files against frozen and latest references. All owned processes exited0, groups empty, no forced cleanup or shutdown sample. The allocation census reported33 keys, no overflow/saturation or failed requests.

In the400-submit-refresh band [2400,2800), there were **11,558 guard-passing requests and2,537,541,264 requested bytes**:28.895 requests and6.344 MB requested per refresh. This is logical requested allocation volume, not resident memory, actual DRAM traffic or GPU bandwidth utilization. The source frame band remains explicitly named; no individual request timestamp was added.

| Actual callsite in source44c2520 | Requests | Requested bytes |
| --- | ---: | ---: |
| CopyTexture output, line1375 | 3,985 | 868,934,032 |
| ResolveBytes staging, line924 | 2,791 | 782,292,224 |
| TransferDisplay color destination, line1890 | 2,391 | 466,825,216 |
| TransferDisplay raw output, line1648 | 2,391 | 419,489,792 |
| Fill backing, line1254 | 0 | 0 |

The counted output requests match the retained ROI's texture-copy and display-transfer counts, but this aggregate equality alone is not proof of every event's CPU-ROI timestamp. Fill-buffer reuse is already effective in this interval; do not repeat a generic fill-pooling experiment. Most frequent requested sizes are212,992,307,200,159,744 and153,600 bytes, with cropped/strided variants also present. The full33-key record stays in the adjacent summary.

The next candidate is source-only: bounded automatic shared Metal heaps with explicitly tracked hazards, distinct non-aliasable buffer objects, original device-allocation fallback, and explicit zeroing of every requested byte. It must preserve all authoritative writer/command references; no retainCount, manual makeAliasable or premature live-buffer reuse. No heap component or gameplay run has occurred yet, and no resource or submission speedup is claimed from this census.

Later status: scoped integration and actual Luigi correctness have now passed; see [scoped transfer heaps](SCOPED-TRANSFER-HEAPS.md). Earlier source-only statements describe their historical gate. Matched performance is still pending.
