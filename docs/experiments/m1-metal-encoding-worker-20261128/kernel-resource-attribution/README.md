# Kernel resource attribution

[Original kernel caller report](REPORT.md) separates allocation from submission. Its reviewed bytes and receipts remain unchanged.

The [distinct outer-caller follow-up](allocation-callers/REPORT.md) resolves all83 observed allocation samples:35direct display-transfer,31texture-copy,7ResolveBytes→display-transfer,7ResolveBytes→depth-import and3ResolveBytes→presentation. Published outputs dominate the observed allocation samples. The proposed temporary color-import pool has no observed sample here and is not selected for runtime. These are sampled stacks, not allocation counts or recoverable durations.
