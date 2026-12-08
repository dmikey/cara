# Cara mainline consolidation, December 7, 2026

This consolidation integrates the pending encrypted-game launch path, Daijishō intents and serialized game switching, GLES screenshot-state restoration, No-JIT source checks and complete cross-platform release automation. It preserves the newer Android writable-data checks, save-state handling, external-display/presentation lifetime, public GLES/OpenGL defaults and current verified download/TestFlight links.

## PR disposition

- #93: integrated, retaining current JNI presentation synchronization rather than reverting to the older window implementation. Java observes native thread completion after cleanup.
- #95: signing/upload helpers and both original policy suites integrated; private current-source TestFlight dispatch and signed-package verification restored within the unified workflow. Fixed-build one-off jobs moved to docs/experiments/legacy-distribution.
- #122: five-platform numbered RC packaging integrated; latest per-platform landing links retained. Scheduled nightlies also verify all five platform products.
- #129: screenshot composition/renderbuffer restoration and retained RG Slide findings integrated.
- #133: generated timer-query wrappers already restored on main; enabled FrameTiming fixture assertions integrated.
- #141: shared CIA/NCCH streaming decryption integrated with its license notices and authored CPU suites. Physical encrypted gameplay remains unverified.
- #91: superseded by the combined RC/signing/nightly workflow, with portability, R8 annotation and Android identity validation preserved.
- #140: no accepted total-CPU win; complete patch and evidence preserved in docs/experiments/mainline-20261207, not enabled as a speedup.

## Preserved work

All 1553 outstanding historical source changes in the old local checkout were recovered from iCloud, committed and pushed at [5e5e5a04](https://github.com/dmikey/cara/commit/5e5e5a04ca94a9da25c478507e76812b999190fe), branch archive/local-checkout-20261207. The old folder is clean on that archive branch; its old main reference was not overwritten. This archive is historical source, not a replacement for current main. No ROMs, save states, keystores, private keys or application packages were staged.

The complete private M1 source and investigation were committed and pushed at [fc0790d8](https://github.com/dmikey/cara/commit/fc0790d839c53b0e6e8044230fffe542b647d351), branch perf/m1-draw-display-composite-20261207. Rejected experiments are additionally preserved in main as patches/reports so source history survives without activating them. Existing remote branch tips are recorded in mainline-branch-inventory-20261207.json; no investigation branches were deleted.

## Validation and limits

Bundled source preflight, all44 merged package/signing tests, and the production copy-collector CPU test passed locally. Initial merged-test imports, Android release shallow history, and an obsolete JNI shutdown notification exposed by CI were corrected before final validation; original failures are retained. Complete Git history is still required for update-safe Android version codes.

GitHub PR143 validates the integrated platform builds. A passing unsigned build is not a signed shipment. The protected signing environment needs the documented identity/profile/keystore configuration; at audit time only App Store Connect upload-key names were present. No new credentials were exported and no new release or TestFlight upload was performed in this consolidation. Public renderer defaults and installed apps were not changed.
