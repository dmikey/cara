# Download Play status

Cara now handles passive UDS spectator connections (type 2) for host broadcasts. A spectator has no player ID, does not authenticate as a player and cannot send game packets. The receive path accepts broadcast data from the selected host on its channel. A host that sets attribute bit 0 denies new spectator connections. Client and host roles retain their existing admission rules.

The DLP discovery decoder validates a complete four-frame advertisement using a session-provided checksum seed and reads the child title ID, chunk size, UTF-16 strings and tiled icon. It rejects incomplete sets and advertisements containing system updates. The HLE helper `NWM_UDS::ReadDownloadPlayAdvertisement` looks at the newest eight queued frames at most on a connected spectator’s channel 1. It checks the selected host, network, radio channel, relay generation and sender. It ignores exact retransmissions and rejects conflicting fragments in the candidate set. It borrows bytes under the receive queue lock without removing packets or caching pointers. A failed read leaves the output untouched. Callers must discard results on session changes.

The eight-frame window is a local work limit, not a protocol guarantee. No wire-level generation marker is known to distinguish two consecutive advertisements with identical session state. A scan must start with a fresh binding and session context. The helper does no work on regular packet delivery.

This does **not** enable end-to-end Download Play. The queue helper remains internal and is not yet called by the guest DLP scan commands. Known unsupported DLP commands now report a DLP error instead of the framework's default success. The existing IsChild stub still reports false. The remaining work includes verifying guest IPC layouts, provisioning the session checksum seed, handling distribution and child validation, installation and wireless reboot handoff. Physical console interoperability and two-device Apple networking are unverified.

## Checks

Compile tests/dlp_discovery_test.cpp and tests/uds_relay_admission_self_test.cpp separately with C++20 and emulator/src on the include path. The offline mode of tests/nwm_relay_hle_live_test.mm exercises spectator service calls against an in-memory relay and generated ARM ELF.

The offline witness requires a Mac software-presentation build. Run the following with the path to that test executable. The ELF and broadcasts are synthetic. No commercial game, external account or radio network is needed.

```sh
python3 tools/make_test_elf.py ../dlp-qa/guest.elf
"$NWM_HLE_TEST" ../dlp-qa/guest.elf ../dlp-qa/run --offline
```

The macOS witness passed all 24 arrival orders and matched the title ID, name, description and first and last icon pixels. It also rejected the wrong network, seed, state and stale partial data after reconnect. Normal guest PullPacket reads still returned the original bytes in order. The iOS SDK syntax check passed. These checks do not establish retail interoperability or confirm any undocumented IPC field.

Protocol references include [NWM](https://www.3dbrew.org/wiki/NWM_Services), [DLP command list](https://www.3dbrew.org/wiki/DLP_Services) and [spectator frame layout](https://www.3dbrew.org/wiki/Download_Play).
