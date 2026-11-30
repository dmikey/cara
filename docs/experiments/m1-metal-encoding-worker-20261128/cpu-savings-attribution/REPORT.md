# Where the retained M1 Metal CPU savings went

This is a new interpretation of the already-closed six-case experiment, not a new emulator run or performance acceptance. Same normal-boot Luigi lab replay, JIT, fixed guest CPU 100%, all timers/sound/1×, frame skip off, pacing and foreground QoS. Every same-renderer selected LCD/state/work/file gate passed in the original bracket; inherited OpenGL/Metal pixel differences remain disclosed. No native, profiler, GPU, build, cache or default changed here.

## Most of the mean saving survives

All values below are milliseconds of CPU per refresh over the exact 400-refresh interval. Means are descriptive; OFF variation was larger than the apparent total saving.

| Metric | OFF mean | ON mean | ON minus OFF |
| --- | ---: | ---: | ---: |
| Entire process, including exited threads | 17.293564 | 17.094149 | -0.199415 |
| Emulation/render owner clock | 13.127349 | 12.896669 | -0.230680 |
| All other threads, including exited threads | 4.166215 | 4.197480 | +0.031265 |
| Task user CPU | 13.309140 | 13.070952 | -0.238188 |
| Task kernel CPU | 3.984426 | 4.023199 | +0.038773 |

The 0.230680 ms lower owner mean is accompanied by 0.199415 ms lower process mean. Only 0.031265 ms is offset in other threads. Task user CPU falls 0.238188 ms while kernel CPU rises 0.038773 ms. Fine thread splitting suggests about 0.028049 ms of the kernel rise is outside the owner; these sequential snapshots are approximate and do not identify a kernel function or a causal transfer.

The original conservative rule still fails: OFF process CPU varied 0.358398 ms, ON varied 0.237328 ms, and the worst-ON versus best-OFF margin was negative. The setting stays OFF. Neither the arithmetic nor the older samples licenses relaxing the frozen criterion. It is inaccurate to say the full owner saving was lost, and equally inaccurate to call the mean difference an accepted speedup.

## An exited worker was missing from the live-thread subtotal

In ON2, thread 1656325 existed at refresh 2400 and was absent at 2800. Process CPU includes its lifetime. The paired-live-thread sum does not. ON2 process minus paired-live CPU is 0.371565 ms/ref, plus small sequential read skew. That unassigned work cannot be attributed to a named driver worker from the surviving snapshots.

The frozen metrics field `nonowner_cpu_ms` sums paired live threads; it should be read as **paired-live nonowner CPU**. Its 0.371565 ms ON2 hole makes that subtotal unsuitable as the entire process's nonowner cost. The supplementary report uses process CPU minus owner clock, preserving exited-thread charges. Original receipts, decision and totals remain untouched. Future reporting should retain both explicit fields and the residual.

## The larger gap is extra kernel CPU

| Renderer/policy | User CPU | Kernel CPU | Total process CPU |
| --- | ---: | ---: | ---: |
| OpenGL controls | 14.144906 | 2.129261 | 16.274169 |
| Metal retained baseline, candidate OFF | 13.309140 | 3.984426 | 17.293564 |
| Metal rejected candidate ON | 13.070952 | 4.023199 | 17.094149 |

For the retained Metal OFF controls, user CPU is 0.835767 ms lower than OpenGL, but kernel CPU is 1.855165 ms higher, leaving 1.019395 ms more total CPU. With the rejected candidate ON, the descriptive total gap is 0.819980 ms. Do not present the candidate as enabled.

Audio contributes 0.200284 ms OFF versus 0.198211 ms ON and is not a positive offset in this bracket. Task performance-level CPU fraction is 99.2135% OFF versus 99.2329% ON; those task-level counters show no meaningful shift to efficiency cores. They do not identify a specific thread's residency, frequency, memory latency or branch behavior.

## Existing running stacks identify the submission-worker role

The earlier, separately recorded 6f CPU profile covers the same exact 2400..2800 guest interval, with running-thread samples only. Five Metal GCD worker IDs have stacks through `-[_MTLCommandQueue _submitAvailableCommandBuffers]`, `IOGPUCommandQueueSubmitCommandBuffers`, and `iokit_user_client_trap`. Their measured thread counters in that recording are kernel-heavy. The OpenGL render worker reaches the same IOGPU submission boundary through the GL driver and its render queue. Five worker IDs do not establish five command queues or concurrent submission: one dispatch lane may migrate among workers.

This recording identifies a driver-submission role; it does not expose kernel internals or assign the newer ON/OFF 0.038773 ms kernel delta to a specific syscall. Kernel call stacks and waiting threads were not recorded. Statistical weights are not measured per-API times and must not be added to the quiet-run CPU budget. Process-local IDs cannot be matched across runs.

The current ordered trace separately observed 194 tracked submissions across five VideoCore frames, about 38.8 per frame. These are tracked command buffers, not a count of kernel submission calls: the retained driver stack explicitly supports submitting multiple buffers together. This is incidence rather than proof of avoidable work. Existing source reviews block generic initial/final poll hoisting because Pending can become Failed between callbacks. Unknown alias, publication, display and error boundaries still require proof before combining submissions. The failed heap and batching experiments remain closed.

The next justified work is precise source/dependency accounting for submission and resource churn. This analysis does not justify removing error checks, using private driver APIs, adding a different waiting policy, changing renderer defaults, or repeating a closed timing bracket.
