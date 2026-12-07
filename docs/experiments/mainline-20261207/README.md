# Preserved M1 investigations, December 7

These are closed experiments and source-only investigations, not enabled optimizations. The checked composite passed selected correctness, but failed its performance gate; raw-resolve PR140 had no demonstrated total CPU win. Full source patches and measurements are retained so no work is lost. Do not apply or enable them as accepted performance fixes. The composite patch series starts from292147c7 and includes the exact tested private source. Private source branch: perf/m1-draw-display-composite-20261207.

The Private-byte exporter audit remains a future design requiring real readback/error/ownership verification, not a completed optimization. The writer-interning audit rejects its original premise. Source/runtime/CPU-only proofs are distinguished in each report.
