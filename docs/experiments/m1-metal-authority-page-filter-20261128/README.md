# Conservative Metal ownership-page hint: correctness PASS, performance unpromoted

Private e3b9ca2, defaultOFF CARA_METAL_AUTHORITY_PAGE_FILTER. A128KiB monotonic bitmap exists only when opted in. Successful Publish marks every written4KiB page before releasing its fault guard; Invalidate never clears history. NativeSegments may return empty early only for a nonempty single-word range whose pages have NEVER had a GPU publication. Multi-word/ever-written/partial/shared pages use the original map and producer-status checks. CheckLane/range/fault checks precede the hint. Every current RAM payload byte is still read by the original callback; this grants no RAM-version or GPU-completion proof.

Revision1 staging is preserved. Source review moved marking INSIDE PublicationUpdate CPU scope before the sole component compile, so its cost cannot disappear into another category. The actual staged Authority.cpp/helper passed8000 independent history/model operations in OFF and ON processes, including boundary/max-address/partial-owner/history/no-clear/failure cases and full current-RAM callback bytes. Actual Mac build and selected gameplay correctness passed.

| ms/ref, exclusive CPU series | OFF first | ON | OFF final |
| --- | ---: | ---: | ---: |
| Vertex capture | 1.02274 | 0.95856 | 0.98463 |
| Mip decode | 0.58607 | 0.54377 | 0.55645 |
| Map update including bitmap marks | 0.43059 | 0.42689 | 0.39684 |
| Owner CPU | 18.50417 | 17.88729 | 17.82426 |
| Process CPU | 22.66319 | 21.87913 | 21.74824 |

All three native processes exited0/reaped/group-empty withcleanup[], and all selected guest state/work/files plus four both-LCD images matched exactly. The small read-side margin does not exceed OFF drift; ON also fails to beat the faster OFF control for owner/process CPU. No net improvement proven: keep OFF. This CPU observer is separate from detailed clocks, so do not compare its absolute frame timings with counter-free replay. The closed row-planner/tracker and old ownership fixture suites were not rerun unchanged.

Local gate/source identities: authority-page-filter-component-1,authority-page-filter-build-1,authority-page-cpu-1,AUTHORITY-PAGE-CPU-SOURCE-READY.json SHA ebba4f304aa0f4f8df634fdc4b6a4340817b6b1aabd9bd7a3313f73522b61c42. Local evidence root /Volumes/Fast/CaraBuild/cara-m1-metal-results-20261127.noindex. See ../m1-metal-ownership-cost-20261128/README.md for the larger matched CPU/worker investigation. No ROMs, saves or image payloads committed.
