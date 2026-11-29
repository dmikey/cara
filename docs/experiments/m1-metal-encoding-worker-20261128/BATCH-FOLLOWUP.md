# Batching follow-up

Source b58011f; JIT/CLK100/all4/sound/full GPU/frame skip0, pacing and both row gathers remainON, coverage1/mapreuse0/pagefilter0. One fresh GL/serial/batched/batched/serial/GL bracket. All six selected state/work/files and four same-renderer both-LCD captures passed; all native exits clean/reaped/groupempty/cleanup[]. All count vectors match. Each batched run encodes the same1536614 draws,1521922 async+14692 synchronous. Queue jobs fell from1614646 in the prior per-draw design to296464 (81.64% fewer); host input byte budget remains32MiB, including full vector capacity for partial packets. Max8 snapshots per host packet; flush before any borrowed clear, original commit or byte/count capacity. No guest draw or update is skipped or capped.

| ms/refresh | GL first | Serial1 | Batch1 | Batch2 | Serial2 | GL final |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Mean | 16.60762 | 16.66507 | 16.65447 | 16.66446 | 16.66548 | 16.60761 |
| p99 | 17.11554 | 18.27567 | 16.93467 | 16.94875 | 17.20696 | 17.53833 |
| Worst | 17.96383 | 21.02942 | 20.36313 | 20.48521 | 20.66696 | 17.65517 |
| Worst rolling120 | 16.67578 | 16.73039 | 16.69731 | 16.69993 | 16.70036 | 16.67697 |
| Owner CPU | 8.91841 | 13.86274 | 12.76920 | 12.75035 | 13.65557 | 8.98960 |
| Process CPU | 15.91812 | 18.11988 | 19.81404 | 19.85005 | 17.89106 | 16.01051 |

Batching removes some of the prior measured worker cost but remains worse than fresh serial controls:19.8140/19.8500ms total process CPU vs18.1199/17.8911ms. Minimum regression1.69415ms exceeds serial drift0.22882ms. Do not call the change a net win or promote it. Between old/new source timing numbers are historical design context; fresh serial controls decide acceptance.

Batch1/2 queue highwater10jobs, errors0/cancelled0/live0. Blocked admissions0/10 respectively: byte pressure, not job capacity, can now occasionally apply because packets own more snapshots. CPU payload charge stays below33554432B; this is not hard aggregate RSS proof. Worker lifetime CPU6.542/6.821s includes startup/teardown and is not the400-refresh scoring interval.

The next source candidate removes duplicate immutable draw metadata validation via an unforgeable owned receipt and moves native draw snapshots instead of copying their resource references. Dynamic command status, retained-reference/device checks, full fresh input bytes and the original grouped deferred/isolated-blend algorithm remain mandatory. A direct low-level encoder wrapper was rejected in source review before any compile or native test because it could bypass those group semantics. Failed source drafts, the move-only component compile failure and corrected vector move reset are preserved; no gameplay failure is retried.
