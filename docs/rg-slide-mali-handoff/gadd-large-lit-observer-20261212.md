# Large lit draw observer

This private default-OFF diagnostic is selected by `Debug.trace_gles_large_lit_draws`.
It requires the existing direct Fine owner-chain replay, forbids simultaneous
transfer-cost mode, and does not enable a different vertex path. It samples lit
accelerated attempts with at least 16,384 guest vertices at refreshes 120, 240,
480, and 720. No title or guest PC selects the samples.

Schema 3 extends the fixed owner-only capture with copied scalar records and
bounded exact object-representation snapshots. VS bool padding is excluded;
Common/lighting object bytes can include padding: a byte difference alone is
not a semantic uniform difference. Diagnostic payload hashes use a custom hash
and must not be joined to shader source digests.
VS snapshot validity and the actual chosen quaternion omission decision are
reported, rather than interpreting policy-dependent stale flags as proof. It observes original source index
ranges, existing index-cache decisions, merged packed-source ranges, current
packed layout/defaults, VS/common/lighting uniform bytes, current shader-stage
keys/digests and the actual arrays/elements/instanced submission. Numeric handles,
cache tokens and diagnostic byte hashes do not establish guest write generations,
alias safety, cross-event GL object lifetime, or transformed-output validity.

The existing topology-cache pair model is reused if already measured. Otherwise
it is computed only for the selected sparse observation, without mutating the
cache or changing its layout.
It counts actual unique source indices and ordered `(source, triangle-first)`
pairs. Its LRU16/32 estimates are hypothetical: they are not measured hardware
vertex invocations or post-transform cache hits. The original reference-quaternion
correction, triangle order, draws and fallback paths are unchanged. Existing
unused-quaternion specialization remains authoritative; entry offset alone is
not shader identity or evidence that a fragment shader consumes that quaternion.

Inclusive elapsed and thread-CPU phases cover the accelerated attempt,
PrepareIOSVertices, cache Find/live comparison, cache-miss expansion/model build,
packed preparation, UploadOrReuse, and the original GL draw call. A separate
observer phase includes sparse pair modeling, bounded payload hashing and copies. Nested values
must not be added. Clocks, copied snapshots and diagnostic scans perturb the run;
this mode is for attribution, not a quiet performance claim or GPU duration.

The existing fixed POD and owner/seal/export lifecycle apply. Foreign ownership,
overflow, malformed records or clock failures invalidate capture. Unsupported
shadow/cube paths keep the whole capture partial. Snapshot copies are capped at
8 KiB each; the fixed export remains bounded by 18 MiB. Mode OFF evaluates no
lazy context or surface details and does not read diagnostic clocks or scan data.

Previous broad lit indexing remains opt-in: the older active Slide comparison
raised graphics CPU from 20.61 to 23.20 ms/refresh despite fewer position requests.
Native attributes plus compact geometry-stage correction also regressed warm
Gadd. This observer is not a repetition or activation of either route.
