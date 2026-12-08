# Fixed depth-only FBO: physically correct, performance rejected

Source75a2a823, both Android backends PASS in48124198576. Exact Atlas/native/engine/state hashes are bound in evidence/gadd-20261208/DEPTH-ONLY-BINARY.json and DEPTH-ONLY-GADD-READY.json. Native engine15853ee0, genuine state345ad7d1, backend2. All original user/private apps, archives and learned caches remain preserved.

B0OFF→B1ON each completed721refreshes and returned normally. Four raw both-LCD captures and metadata/ticks, all logged original staging/LUT/reuse/topology/work counts, original shader requests, and NAND/SDMC/sysdata digests matched exactly. Both panels at all four checkpoints were opened. ON selected20eligible depth-only draws/ref, first attachment once then2,400hits per120-refresh scored window, failure0. Color attachment calls fell42→7/ref. This proves this selected replay, not universal game compatibility or whole-VRAM equality.

The ordered instrumented pair charged graphics owner CPU20.820→18.312ms/ref, but guest execution5.235→6.127ms/ref. Attachment elapsed fell2.855→0.135ms/ref and submit elapsed5.081→3.844ms/ref. These nested spans include diagnostics and must not be added. They did not predict a whole-workload win.

One new quiet R1OFF/P1ON/P2ON/R2OFF bracket completed, all normal source/binary/seed/cache/settings identical except the policy; JIT, fixed guestCLK100%,1×, sound, accepted reuse and frame skip OFF. No phase/category clocks, native proof readbacks or external observers. All four physical logs passed the repaired v2 reader:36numbered chunks, exact600raw scored refreshes121–720 and two valid owner CPU reads. The old invalid O1 was not reused or completed.

| Case | Owner CPU ms/ref | ROI wall ms/ref | p50 ms | p99 ms | Worst ms / refresh | Whole-process lifetime CPU s |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| R1 OFF |27.612589|33.361983|33.168673|39.237308|47.004500 /476|33.69|
| P1 ON |27.375425|34.936718|34.982885|40.735769|51.122385 /646|33.60|
| P2 ON |27.457032|35.147980|35.241770|41.654538|42.746923 /416|34.89|
| R2 OFF |27.350685|34.034594|33.861116|42.085385|45.712731 /538|33.41|

OFF owner-CPU drift0.261904ms/ref; neither ON clears both controls beyond drift. OFF wall drift0.672611ms/ref; both ON wall values are worse than both controls. Worst-tail, native duration and lifetime process CPU guards also failed. Process CPU comes from owned post-exit/proc/PID/stat user/system ticks at100Hz; it includes all process threads, startup/teardown and presentation and is not added to wall or ROI CPU. The binary is unchanged across the bracket. Driver cache warmth is unknown; both policies had already been used before timing.

**Decision: CLOSED OFF. No repeat, promotion or default change.** Reducing one API counter shifted cost elsewhere. The data do not by themselves identify GPU pass boundaries, kernel lock causes, clock changes or memory-bus saturation. Do not claim the2.5ms diagnostic category drop as a quiet gain or use these data to promise10ms graphics CPU.

## Accepted independent repair

T1's full PID log exposed a post-stop GL call without a current EGL context. The direct path unbound before system.Shutdown destroyed GL resources. Commit4ac4c5ff keeps the owner context current under existing presenter exclusion through core destruction, then unbinds. All six B0/B1/R1/P1/P2/R2 native returns were clean, with no no-current-context warning, fatal signal or runtime GLES callback errors. This is an exit/resource-lifetime fix, not the scored CPU improvement. It is isolated for mainlining.

The source-only fill-state-inheritance proposal remains uncompiled in proposals/. A distinct future investigation may preserve the regular framebuffer while all color writes are disabled, but must prove no sampled texture/storage feedback, no guest/host alias with depth, and no effective framebuffer-size change. It must retain all draws/shaders/timing and reject unknown ownership; it cannot blindly suppress the observed detachments. Such a proposal is not validated by this failed FBO route.
