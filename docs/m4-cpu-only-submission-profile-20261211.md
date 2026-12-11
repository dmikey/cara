# M4 CPU-only submission profile, 2026-12-11

The standard Time Profiler pair used the unchanged private 1211.7 observer binary. The actual trace metadata confirms context-switch sampling, waiting-thread recording and kernel stacks were all off. Fine renderer timing/counters were off. FastInterp remained at 100% guest CPU, all four timers, sound, 1× resolution, a 100% cap and frame skip off. Metal retained parallel parsing and MSL emission, packing, cache24 and bytes-only transfers; the new SIMD, gather and publication-ledger candidates were all off.

Both runs passed target/PID, selected LCD captures, persistent files, guest tick/PICA windows and owned cleanup. All 3,000 per-refresh list/draw/top-swap vectors matched between backends. These are diagnostic profiles, not another quiet acceptance bracket.

## Sampling coverage and a corrected measurement trap

Context-switch profiles attributed long parked thread intervals to kernel wait stacks sometimes labelled Running. Those weights cannot be interpreted as CPU consumption. The CPU-only recording removes that event weighting. Even here, sample weights remain statistical attribution, not measured CPU durations.

Metal completed-refresh markers covered 335–3000; GLES 678–3000. The first owner reader required the opening 531 marker and failed for GLES. Its failure is preserved. Revised offline readers require continuous full coverage and compare only 679–1200 and 2401–2760. No native run was repeated and no GLES cold-opening sample claim is made.

## Where the extra worker work appears

The leading non-owner path in both backends was:

```text
iokit_user_client_trap
  IOGPUCommandQueueSubmitCommandBuffers
  IOGPUMetalCommandQueue::_submitCommandBuffers:count:
  IOGPUMetalCommandQueue::submitCommandBuffers:count:
  MTLCommandQueue::_submitAvailableCommandBuffers
```

| Fully covered refreshes | Metal submission-path sample weight | GLES submission-path sample weight |
| --- | ---: | ---: |
| 679–1200 | 751 | 542 |
| 2401–2760 | 484 | 299 |

Weights are in the profiler’s millisecond-equivalent units, not durations spent on a CPU or GPU. The warm path had about 1.62× as much native-Metal sample weight. Pool-thread entry and resource-release/reset paths were also more prominent for Metal, but unresolved scheduler entry stacks do not identify useful application work and are not a basis for changing QoS.

Both backends reaching this lower submission family does not establish a general implementation claim about every Apple GLES driver. It identifies the common service path observed on this device. The next queue investigation should measure actual command-buffer count, resource churn and mandatory draw/copy/display boundaries, then combine only work with a complete ordering/ownership proof. Removing range/error checks or deferring required guest-visible completion is not justified.

This is also a useful boundary for future backends: keep guest ownership, exact byte ranges, ordering and failure propagation portable; measure submission/fence/resource strategy separately for each API. No Vulkan work is implemented here.

## Results retained from the isolated CPU experiments

- Checked GPU row gathers saved 0.748375 ms owner CPU and 0.787067 ms process CPU per warm refresh, but failed p99/late-window guards. They remain off by default.
- Sealed native publication validation saved 0.394925 ms owner CPU and 0.396010 ms process CPU per warm refresh, but also failed tail guards. It remains off by default.
- These are separate comparisons and their savings cannot be added without a matched combined experiment. Both preserved the same-parser opening window and selected screen/work/file parity.
- The public renderer remains GLES. No release or public settings changed.

[Row-gather comparison](m4-resolved-row-gather-20261211.md) · [Publication comparison](m4-native-publish-ledger-20261211.md) · [Probe-free caller profiles](m4-production-cpu-trace-20261211.md)

Raw traces and failed/revised analysis receipts remain under `/Volumes/Fast/GPT/cara-m1-private-byte-output-20261209/artifacts/m4-cpu-only-trace-20261211`.
