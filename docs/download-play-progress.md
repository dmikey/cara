# Download Play status

Cara now handles passive UDS spectator connections (type 2) for host broadcasts. A spectator has no player ID, does not authenticate as a player and cannot send game packets. The receive path accepts broadcast data from the selected host on its channel. A host that sets attribute bit 0 denies new spectator connections. Client and host roles retain their existing admission rules.

The DLP discovery decoder validates a complete four-frame advertisement using a session-provided checksum seed and reads the child title ID, chunk size, UTF-16 strings and tiled icon. It rejects incomplete sets and advertisements containing system updates. The HLE helper `NWM_UDS::ReadDownloadPlayAdvertisement` looks at the newest eight queued frames at most on a connected spectator’s channel 1. It checks the selected host, network, radio channel, relay generation and sender. It ignores exact retransmissions and rejects conflicting fragments in the candidate set. It borrows bytes under the receive queue lock without removing packets or caching pointers. A failed read leaves the output untouched. Callers must discard results on session changes.

The eight-frame window is a local work limit, not a protocol guarantee. No wire-level generation marker is known to distinguish two consecutive advertisements with identical session state. A scan must start with a fresh binding and session context. The helper does no work on regular packet delivery.

## Nearby discovery with two game copies

Cara uses a separate local protocol for FKCL and SRVR on Apple Nearby before the game starts its regular UDS network. Each player needs a copy. The host sends the child title ID, sizes, localized text and tiled icon in four packets using a per-scan nonce. Version 2 adds a CRC32 trailer to each advertisement so accidental corruption is checked separately from the guest frame checksum. Nearby handles peer admission.

The supported layout is a cartridge image with one child at index zero in partition 2. The reader checks the root CIA name, package bounds, TMD title ID and SMDH icon. Metadata checks do not authenticate packages for execution. Installed titles and multi-child layouts need separate support.

See the [local multiplayer notes](apple-nearby-play.md) for game tests. Ordinary pairing never shares executable content.

## Single-copy tests on Apple devices

The private Mac and iPad frontends share a native guest for supported plaintext children. No retail single-copy match has been verified. The ordinary release does not expose this experiment.

The guest service (CLNT) supports scanning without a known title, reading the host and game details, status, forgetting the result and closing the session. The two-copy service (FKCL) still requires an exact title. A generated guest verified CLNT through the emulated network queue. Native Apple Download Play handles the transfer independently. CLNT installation, system downloads and the complete system application remain unsupported.

The service split follows [Azahar's client work](https://github.com/azahar-emu/azahar/pull/1741) and [server work](https://github.com/azahar-emu/azahar/pull/1828). Cara uses its own packet format. It does not claim wire compatibility with Azahar or a physical 3DS.

On Mac both parties must explicitly opt in with diagnostics enabled. The host uses the cartridge path, `--relay-stdin --share-download-play` and the local host endpoint. The guest uses `--download-play --relay-stdin` and the local join endpoint. Supply the guest with an independently trusted 16-digit hex `CARA_DLP_CHILD_ID` and lowercase `CARA_DLP_CHILD_SHA256` for the complete child CIA including metadata. Never trust a digest supplied by the peer. Only use isolated profiles for diagnostics.

The host checks the advertised identity against the current cartridge partition, requires a single unencrypted child and checks its executable header. The guest caps the offer at 64 MiB, checks the expected length and digest, and validates the file again through a thread-scoped loader. It opens only the temporary private file, never installs it, and removes it on ordinary exit or handled failure. Forced termination can leave temporary data behind. The child receives a one-shot wireless boot handoff after load. The host receives launch acknowledgement only after the running process and registered title match. Acknowledgement does not prove that a game established its subsequent UDS connection.

The private iPad guest is under Settings → Local multiplayer → Download Play. Enter the host’s Nearby code to discover the advertised game, then confirm the title. A physical test launch can pin the child ID and supply the pairing code in CARA_DLP_ROOM to skip the prompt. A code alone never authorizes executing a package. The guest skips library registration, recent-game bookmarks, resume restoration and exit save capture. Use a separate QA container.

Each transfer uses 1,400-byte chunks and a 16-chunk window. The receiver reports contiguous bytes, and the sender reports confirmed bytes. Dropped acknowledgements are retried. Cancellation releases the transfer buffer locally even when the network cannot deliver the cancellation. Replacing the session invalidates the transfer.

### Reproduce without a game

Run on macOS with a Nearby-enabled native Cara build and an absolute private TMPDIR.

```sh
python3 -B tests/dlp_nearby_test.py /path/to/cara
python3 -B tests/dlp_nearby_test.py /path/to/cara --large
```

This compiles a test host using the Apple transport and a generated ARM fixture. On the M1, the guest refused a wrong digest, then accepted a 34,240-byte child, booted, acknowledged launch, ran 360 refreshes and exited with no staging directory left. Separate reboot tests cover APT, wrong titles, stale handoffs and reboot cleanup. The large variant adds 25 MiB of zero padding to the generated executable. The wrong-digest and approved-launch cases passed at both sizes using two processes on one Mac.

Mario Kart 7 USA reached the child request twice. The host reported an encrypted child and sent no package. All seven children found in the loose-file sample had the encrypted content flag. A playable parent does not establish a playable child. Use two copies for Mario Kart 7. Retail single-copy gameplay and console interoperability remain unverified.

### M1 host and M4 iPad guest

The private iPad test used a fresh app container with zero files in Documents. The original Cara library was untouched. Pairing used Apple Nearby. The installed QA build used private compiler flags and an execution probe. For future local-only builds use CARA_IOS_PRIVATE_DLP=ON and CARA_IOS_PUBLIC_SHARING=OFF. Configuration and plist merge checks confirmed only the local play service is listed in this configuration, and neither service in the default restricted configuration.

* A generated 34,240-byte ARM guest failed its first handoff after local network approval. Two subsequent runs reached 120 frames with FastInterp and returned the expected r0 value of 42. The original failure was not isolated. A deliberately wrong digest prevented launch and no game files or staging folder remained after testing.
* On both Mario Kart 7 USA attempts the iPad discovered 0004000100030800. The host declined the encrypted package before sending payload bytes. The guest never entered the race.
* The first refusal disconnected a visitor before admission and invalidated the host service. Mario Kart raised fatal result 0xE0A0AC01. The fix clears the unadmitted visitor while retaining the accepting host session. In the second attempt the M1 displayed the waiting room at refresh 1501, accepted B and showed the room list at 2161. Both panels were checked in the composed GPU output. The CPU-only readback images were blank. Reconnecting a new peer without starting a new Nearby session was not tested.

## Checks

Run `bash tests/run_apple_feature_checks.sh` for the advertisement codec, bounded child metadata reads, every truncated fixture length, scan expiry, corruption, retransmission and peer isolation. Compile tests/dlp_discovery_test.cpp and tests/uds_relay_admission_self_test.cpp separately with C++20 and emulator/src on the include path. The offline mode of tests/nwm_relay_hle_live_test.mm exercises spectator service calls against an in-memory relay and generated ARM ELF.

The offline witness requires a Mac software-presentation build. Run the following with the path to that test executable. The ELF and broadcasts are synthetic. No commercial game, external account or radio network is needed.

```sh
python3 tools/make_test_elf.py ../dlp-qa/guest.elf
"$NWM_HLE_TEST" ../dlp-qa/guest.elf ../dlp-qa/run --offline
```

The macOS witness passed all 24 arrival orders and matched the title ID, name, description and first and last icon pixels. It also rejected the wrong network, seed, state and stale partial data after reconnect. Normal guest PullPacket reads still returned the original bytes in order. The iOS SDK syntax check passed. These checks do not establish retail interoperability or confirm any undocumented IPC field.

Protocol references include [NWM](https://www.3dbrew.org/wiki/NWM_Services), [DLP command list](https://www.3dbrew.org/wiki/DLP_Services) and [spectator frame layout](https://www.3dbrew.org/wiki/Download_Play).
