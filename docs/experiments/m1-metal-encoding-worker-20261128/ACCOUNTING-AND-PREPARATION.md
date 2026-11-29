# Follow-up: task accounting and immutable input preparation

The safe frame-identity worker did not beat serial Metal in total process CPU.
These experiments remain private, with the worker disabled in the performance
preset. They preserve the original full vertex work and quaternion correction.
Every completed matched series checked the same four selected captures of both
LCDs, guest state/ticks/PCs, files and required draw/transfer/fill counts. The
existing upper-screen precision differences between GL and Metal remain; exact
same-renderer pixels do not establish cross-renderer upper-screen equality.

| Change | Serial Metal process CPU, ms/refresh | Changed worker process CPU | Decision |
| --- | --- | --- | --- |
| Compact exclusively owned CPU slot selection | 17.8840 / 17.7078 | 19.3575 / 19.3596 | No net saving |
| Worker USER_INITIATED QoS | 18.0533 / 17.8102 | 19.3221 / 19.3232 | Neutral against worker QoS default 19.3739 / 19.3216 |
| Prepared immutable GPU inputs and 3440-byte uniform snapshots | 17.8925 / 18.1067 | 19.2061 / 19.2998 | No net saving |

The preparation experiment does retain a useful ownership result: 1,521,220 draws
used owned immutable prepared resources; the queue's observed high declared charge
fell to 2,338,384 bytes. This is not total process memory or a hard aggregate RSS
bound. All 1,536,614 native encoded draws remained, including 14,692 synchronous
clear paths. The current preparation still allocates an owned resource packet per
draw; it is not allocation-free.

## Separate diagnostic profiles

The serial and prepared-worker profiles each completed one separate 3000-refresh
replay and an owned two-second stack sampler after capture 2400. These are not
quiet timing comparisons. The process-usage interval includes sampler symbolication
and differs: 3.660 s serial, 4.001 s worker. Absolute instruction totals cannot be
compared as instructions per refresh across these intervals.

The actual SDK v6 task counters put 98.07% of serial CPU and 98.69% of worker CPU
on performance cores. Their kernel CPU fractions were 23.87% and 24.49%; aggregate
cycles/instruction were 0.4286 and 0.4314. These observations do not establish cache
misses, branch misses, thread placement, CPU frequency or GPU utilization. They do
not support blaming the regression on efficiency-core scheduling.

Task CPU time fields are Mach ticks on this M1 (125/3 ns per tick), not nanoseconds.
An initial interpretation guard stopped before launching any native process or
sampler. Its failed script/receipt are retained. The corrected interpretation was
checked against the parent process CPU clock and the actual local SDK struct.
[Apple XNU task accounting](https://github.com/apple-oss-distributions/xnu/blob/main/doc/observability/recount.md)

The worker stack exposed two-stage acknowledgement of synchronous work: Call
fulfilled a promise before input cleanup/stat retirement, then Commit called Drain.
A new private CallRetired route acknowledges after cleanup and retirement, retaining
commit-before-authority-publication and canonical first-error propagation. Its
new actual-header component passed FIFO, owned input destruction, success/error
retirement, queued/running cancellation, executing-byte backpressure, legacy Call,
nested Call, self-wait rejection, and non-draining of later work. Runtime results
are recorded separately after the complete bracket; the component is not a game
performance result.

A standalone ARC move probe also confirmed that moving the actual TexturedMetalDraw
clears its source strong Objective-C resource reference. Generic move experiments
are not evidence of a hidden ARC resource copy in this build.

Original full receipts, failures and scripts remain under the local evidence root
`/Volumes/Fast/CaraBuild/cara-m1-metal-results-20261127.noindex`. Derived summaries
here bind them by SHA-256 instead of checking thousands of repeated background
service observations into the review branch. No services or user applications
were stopped, and no mobile device or public default was changed.
