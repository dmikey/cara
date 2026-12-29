# Physical amiibo saves on iPhone

**Cara reads figure identities only.** A successful scan can show a figure card or present the figure to a game. It does not read or update game progress on the figure. Do not rely on an in-game save confirmation as proof that a figure was updated.

## What the public APIs support

Apple documents tag discovery, reading and writing for supported tag protocols. The TAG entitlement gives Cara access to reader sessions. It does not define how to store an amiibo game save. [Core NFC](https://developer.apple.com/documentation/corenfc/) · [Tag reader sessions](https://developer.apple.com/documentation/CoreNFC/NFCTagReaderSession) · [NDEF tags](https://developer.apple.com/documentation/corenfc/nfcndeftag)

Nintendo documents compatible games and systems. An amiibo can hold one game's writable data while remaining usable with read-only games. Replacing that data could lose progress. [Nintendo amiibo FAQ](https://www.nintendo.com/us/amiibo/) · [Nintendo save data limits](https://www.nintendo.com/au/support/articles/how-much-game-data-can-i-store-on-an-amiibo-at-any-one-time/)

The public documentation reviewed did not identify a Nintendo-supported iOS API for third-party apps to commit game saves to genuine figures. A generic tag write would not establish a valid save. Cara has no physical write backend.

## Source audit and correction

- [Figure reader](../emulator/src/ios/figure_reader.h) reads the identity and closes the session. [The iOS shell](../emulator/src/ios/main.mm) separates the Settings card from the in-game handoff.
- [The emulated NFC service](../emulator/src/core/hle/service/nfc/nfc.cpp) receives an identity in `PresentFigure`. `LoadAmiiboData` changes the emulated state. `GetAmiiboConfig` supplies placeholder write metadata and zero application data size for this path. Neither proves that saved data exists on a physical figure.
- Both [nfc:u](../emulator/src/core/hle/service/nfc/nfc_u.cpp) and [nfc:m](../emulator/src/core/hle/service/nfc/nfc_m.cpp) now reject `OpenAppData`, `InitializeWriteAppData`, `ReadAppData`, `WriteAppData`, `UpdateStoredAmiiboData` and `GetAppDataInitStruct`. The manager also rejects `SetAmiiboSettings`. They return Cara’s permanent `NotSupported` NFC error. No reader session is started.
- At revision ce94a6a, [the generic service fallback](../emulator/src/core/hle/service/service.cpp) logged these operations and returned zero. The NFC-specific handler leaves the fallback and unrelated services unchanged. This is an emulator capability error. An exact hardware error code has not been verified.

## Offline regression test

Build [the service test](../tests/nfc_read_only_hle.cpp) against Cara's core and software presentation backend. Generate the guest locally with `python3 tools/make_test_elf.py ../guest.elf` and run `"$NFC_HLE_TEST" ../guest.elf ../fresh-output` with a new output directory. The test dispatches 13 operations through the two actual service tables before scanning, with a synthetic identity loaded and after removal. It checks error module, result and reply size, plus scan, identification and removal behavior. It uses no commercial title, physical reader or saved figure data.

## Conditions before enabling any physical save

1. Establish an authorized, documented game-save provider for the platform and target title. Keep Settings scans read-only.
2. Verify the guest service responses for unsupported operations, tag removal, wrong title, cancellation and failure. Never report persistence merely because a scan completed.
3. Require explicit consent for a particular figure and title. Protect existing progress and reject a different figure or title. Never replay writes from emulator checkpoints or cloud sync.
4. Verify persistence independently using a compatible game and a designated test figure before advertising support.

No device session was started and no figure or dump was modified.
