# Mali counter baseline and ownership findings

The private350 RG Slide run closed with JIT, GLES1x, fixedCLK100, frame skip OFF and existing UBO/state/packed reuse ON. Six selected both-LCD/ticks/work/files checkpoints matched; all owned jobs closed. No performance gain is inferred by comparing350 with a different retained observer run.

The compile-free121–241 window measured graphicsCPU23.06ms/refresh, guestJIT5.43ms, submitelapsed5.86ms, and sampled submission CPU/wall94.16%. On-CPU time can include driver spinning. Twenty-eight fresh counter intervals were conservatively contained in that phase. GPU activity cycles/s is a lower bound, not actual busy percent or a clock reading. MaliTilerPosShadWaitCy denotes outstanding position-shading activity, not FIFO-full backpressure. Fragment queue issue waiting indicates busy processor resources, not proof of ALU or memory-bus saturation.

The host observation budget was corrected before the new run to use an explicit shared CLOCK_MONOTONIC basis. Earlier cross-process Python-monotonic budget labels were withdrawn without changing their retained pixel/work results. A failed349 diagnostic omitted its compiled-out reporter markers and was stopped before install;350 used a reviewed clock-only probe instead.

A proposed early snapshot reuse remains source-blocked: the actual Android build admits an asynchronous RPC guest-memory writer, and multithread DSP-LLE can write raw FCRAM. Allocation lifetime and sequential guest cores cannot establish snapshot consistency. No unsafe reuse overlay or fake fixture was admitted. Services were not disabled to manufacture a speedup.
