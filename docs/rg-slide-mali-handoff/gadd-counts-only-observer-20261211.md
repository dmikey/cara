# Counts-only observer source, December 11, 2026

The missing measurement capability is implemented behind the private, default-OFF `Debug.profile_work_counts_only` key. **No Android binary, device replay, performance win or default activation is established yet.** Public settings and renderer defaults are unchanged.

The existing `Counters.enabled` still admits work bookkeeping. A separate `clocked` bit defaults true; the private mode disables phase wall/thread-CPU reads while retaining the original shared scope work increments. Texture acquisition counts calls before its timing gate. The mixed lighting/fog post-upload block retains its upload-kind and byte increments with a separate clock guard. Window/load resets preserve both collection bits. Existing unconditional repack timing is suppressed only in this mode; all copying, GL calls, validation and ownership remain intact. Cache persistence/debounce, guest timing, pacing, frame statistics and the two explicit ROI clock reads are retained. `clocked=false` describes phase diagnostics, not every host clock in the emulator.

The private mode requires frames-only/direct GLES, a first BootGame in a fresh process, and no conflicting independent timing diagnostic. The first-BootGame check does not prove that no helper could ever have run earlier; the actual fresh-app/binary/positive-work gates remain required. Source review rejects attachment/draw-cost/category/StateApply/shader census/GPU swap/readback wait/texture-copy/surface upload/flush/validation/PICA profiling combinations rather than silently relabeling them.

## Bounded integer schema

A new writer exports205 integer fields in52 bounded chunks per window, explicitly tagged `clock_scope=phase clocked=false timings_measured=false timings_present=false`. No duration or sampled-CPU fields are exported. Exact part/name/owner/source/work closure is mandatory; a missing/truncated/duplicate/unknown record is a failed observation. Saturated sentinels are rejected, while the original unsigned counter update arithmetic remains unchanged; bounded native runs and exact work/metadata reconciliation are still required.

The205 fields are a schema inventory, not proof of205 active producer paths. Boundary/mailbox and denied PostIRQ diagnostics are disabled and **unmeasured**; their zeros do not mean no waits. Independent optional probe fields likewise need their own availability witness. Cache/wait/status counts are distinct from guest/host work; no descriptive category relaxes the old strict work-vector fields. The actual required subset and availability classifications are frozen in the [inventory](evidence/counts-only-source-20261211/INTEGER-FIELD-INVENTORY.json).

## Actual CPU component gate

One standalone compile and run passed ASan/UBSan:2.308s compile and0.573s helper launch-to-observed-reap. Both owned children exited0, reaped with empty groups and no forced cleanup, after5+2 proper-host quiet checks. No compiler warnings or sanitizer errors occurred; leak detection was off on this Mac and no leak proof is claimed.

The fixture executes4,480 actual shared phase scopes, all eight texture acquisition groups, the actual mixed LUT bookkeeping helper and category-clock guards. The fixed synthetic events produce equal205-field integer snapshots across clocked/unclocked modes. Clocked hooks observed9,760 wall and68 CPU reads; unclocked phase hooks observed0/0. The actual category scope remains clock-free while direct ROI clock access remains available. Bounded chunk output, long integer fields, unsigned boundary/sentinel rejection, invalid metadata, failed callbacks and reset-policy retention passed.

That proves the exercised shared component subsets and schema transport—not JNI, actual GL execution, all real producer paths, game pixels, performance, or Android code generation. [CPU gate and exact source hashes](evidence/counts-only-source-20261211/CPU-COMPONENT-GATE.json).

## Next gates

The existing narrow `android.yml` workflow can build only the Atlas/GLES32 APK matrix and native symbol artifacts, with all dispatch booleans false. Broad automatic CI and the closed104-case component suite need not be rerun; the research push is marked skip-CI and no workflow changes are introduced. Both actual APKs, source/build IDs, native symbols, non-test clock code, signature and new natural engine fingerprint must pass admission before private installation.

A genuine normal-boot Gadd seed matching that fingerprint is mandatory. The old archive cannot be relabeled. Observer correctness must show positive real PICA/draw/upload/index/LUT/remap paths, exact prior required-work vectors and three remaps/ref, plus both LCDs/ticks/files. Warm LUT zeros are legitimate only with a cold initialization witness. Only then can the controlled completion-policy pair and one strict drift-bounded timing quartet be released. No quieter-looking zero field substitutes for unobserved work. [Exact prospective build/device gates](evidence/counts-only-source-20261211/PRIVATE-BUILD-AND-DEVICE-PLAN.json).


## Strict post-exit reader

`tools/read_frame_work_counts.py` accepts the complete owner-bound six-window,
52-part integer ledger only after the checked load and before the checked stop.
This ordering follows the current bound JNI source: work export is inside the
RunLoop iteration; the final 721 window precedes the next iteration’s stop check.
The log bytes and inventory are read once and hashed from the same parsed bytes;
outputs use exclusive creation to preserve prior receipts.

The first and only bounded reader CPU fixture passed seven clearly synthetic
unittest methods, including incomplete/reordered work, incorrect identity, clock
metadata, saturated values, log-size limits and mutate-after-read provenance.
The original host monitor observed exit 0, an empty owned session and no cleanup
in 0.594 seconds. This proves decoder transport and rejection behavior, not
actual Android count producers, both screens, phase clock suppression on the
device, or a speed gain. The C++ observer suite was not repeated.

[Reader source binding and clean CPU receipt](evidence/counts-only-source-20261211/reader/)


## Android compile and offline artifact audit

The unchanged narrow Android workflow completed both Atlas and GLES32 APK jobs
on source `5521aebeb062a6fd150321f8220fca86486dd184` in
[run 48938523529](https://github.com/dmikey/cara/actions/runs/48938523529).
The production-release and ordered-probe jobs were skipped. This is an Android
matrix compile result, not all-platform CI or a device performance result.

The Atlas stripped and unstripped native images have identical `.text` and GNU
build ID. The actual fingerprint getter yields
`1f38384dbd1bb83f29061b7b801e4d4e8f5a4050e255d260ddd078bf489ed83d`.
The audit found all 205 field names and admission markers in allocated native
sections, both CPU backends, and no shader JIT or actual test-clock hook symbols.
A first audit incorrectly expected only one shared library; the corrected audit
explicitly verifies source-built `libyuv.so` alongside `libmain.so`, retaining
the failed receipt.

The CI debug signer differs from the installed private profiling signer. This
APK must not be installed as-is. The existing authorized profiling signer,
actual manifest checks, a genuine normal-boot seed with the new fingerprint,
and real count/LCD/tick/file closure remain required. No signing, installation,
new seed, native replay or performance gain is claimed by this stage.

[Offline audit and signer precheck](evidence/counts-only-source-20261211/artifact/)


## Private signing closure

The original authorized Cara Local Profiling identity was recovered by its known
protected path and reused. Its public certificate exactly matches the existing
private app. The fresh APK’s actual binary manifest identifies
`org.cara.emu.debug` with the Android-namespaced debuggable flag before signing.
Signature verification passed afterward, and both native libraries and the
manifest remained byte-identical. The signed APK SHA-256 is
`7cc562fc093d7646d7d49d8cf9bbf3b528d6ef5c8953bef9242b95bc45818bf6`.

The reviewed, 30-second-bounded signing stage completed once in 2.457 seconds,
exit 0, reaped with no remaining owned processes or cleanup. Credentials were
consumed through protected file arguments; no secret material or hashes were
exported. This resolves certificate compatibility only. Installation, a genuine
new-fingerprint seed and the physical observer/work/LCD checks remain pending.

[Public signing gate and source review](evidence/counts-only-source-20261211/signing/)


## Private installation and separate post-install closure

The first installation case stopped before the install command because its
path allowlist omitted Android’s `~~` randomized APK directory. That failed
case remains closed. A strict exact-package path parser with shell quoting
passed a new bounded CPU fixture using one retained historical Android path
and synthetic valid/malicious inputs.

The separately reviewed INSTALL2 command returned exit 0 and installed the exact
signed APK. Its wrapper still failed because it required `Success` to be the
last merged output line. The 159-byte tool output was not retained, so its exact
contents and ordering cannot be reconstructed. Reconciliation independently
confirmed the new APK hash and closed private process. The installation was
not repeated, and this failed case has not been relabeled a full pass. Future
helpers must retain bounded, nonsecret diagnostic output on failure.

A separate **read-only** verifier passed in 1.145 seconds, exit 0, owned process
reaped and no cleanup. It confirmed the exact signed APK SHA above, unchanged
old frozen seed and active configuration hashes, and absent private/protected
Cara processes. This proves those selected postconditions, not all user data
or game compatibility. The public Cara package was not updated. No ROM has
booted under this observer, and no new-fingerprint seed or speed gain is claimed.

[Install failures, path proof and read-only closure](evidence/counts-only-source-20261211/install/)

## Physical follow-up

The later [genuine-seed and physical observer proof](gadd-counts-observer-physical-20261212.md)
now closes normal new-fingerprint save provenance, actual native restore, six
complete counts windows and selected both-screen parity. The earlier installation
and seed-wrapper failures remain failures; no performance gain is claimed.
