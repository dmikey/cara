# Download Play status

Cara now handles passive UDS spectator connections (type 2) for host broadcasts. A spectator has no player ID, does not authenticate as a player and cannot send game packets. The receive path accepts broadcast data from the selected host on its channel. A host that sets attribute bit 0 denies new spectator connections. Client and host roles retain their existing admission rules.

The standalone DLP discovery decoder validates a complete four-frame advertisement using a session-provided checksum seed and reads the child title ID, chunk size, UTF-16 strings and tiled icon. It rejects incomplete sets and advertisements containing system updates. The caller must keep different hosts and scan epochs separate.

This does **not** enable end-to-end Download Play. The decoder is not yet wired into the HLE DLP scan commands. Known unsupported DLP commands now report a DLP error instead of the framework's default success. The existing IsChild stub still reports false. The remaining work includes verifying guest IPC layouts, provisioning the session checksum seed, handling distribution and child validation, installation and wireless reboot handoff. Physical console interoperability and two-device Apple networking are unverified.

## Checks

Compile tests/dlp_discovery_test.cpp and tests/uds_relay_admission_self_test.cpp separately with C++20 and emulator/src on the include path. The offline mode of tests/nwm_relay_hle_live_test.mm exercises spectator service calls against an in-memory relay and generated ARM ELF.

Protocol references include [NWM](https://www.3dbrew.org/wiki/NWM_Services), [DLP command list](https://www.3dbrew.org/wiki/DLP_Services) and [spectator frame layout](https://www.3dbrew.org/wiki/Download_Play).
