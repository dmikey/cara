# Nearby local wireless on Apple devices

In an iOS development build with public sharing enabled, start the same game
and revision on both devices. Open **Local multiplayer → Private room**.
Choose **Host Nearby Game** on one device. On the second device choose
**Enter Nearby Code…** and enter the 12 digits from the host. Grant local
network access when prompted. Pairing times out after 90 seconds. After both
devices connect, use the game's own local wireless menu. Disconnect before
switching modes. The existing secure WebSocket room remains available separately.

Nearby play uses Apple's MultipeerConnectivity with required encryption.
It advertises a random session name and four digits for discovery. Both devices
prove knowledge of the full code using HMAC-SHA256 over their roles and random
peer names. Only use fresh codes with trusted nearby players. This is a
short-lived pairing mechanism, with no account authentication or persistent
device trust. One peer is permitted. Discovery stops when an invitation is
sent or accepted. A mismatch, timeout or link failure requires a new attempt.

The host and guest exchange only bounded UDS Wi-Fi envelopes over reliable
messages. The transport supplies membership locally, validates each packet
and reuses the emulation worker's existing delivery queue. It rejects streams
and resource transfers. It never falls back to a relay. Ordinary local play requires a copy on each device.
The [Mac Download Play experiment](download-play-progress.md) has a separate
opt-in guest for a temporary child. It is not enabled by normal pairing.

Nearby StreetPass remains a separate opt-in library service for public messages
between registered games. It does not require a multiplayer session. Its service
type is cara-pass-v1. Direct play uses cara-play-v1. Restricted iOS builds omit
the nearby controls and transport. Native Mac development builds can select
the transport with the existing `--relay-stdin` argument. Pass a single JSON
line from a private pipe with `endpoint` set to `cara-nearby://host` or
`cara-nearby://join`, `room` set to a fresh 12-digit string and `password` set
to the empty string. Keep the code out of command arguments and logs.

## Validation

Run the host-only packet test from the checkout root.

```sh
clang++ -std=c++17 -Iemulator/src emulator/src/network/nearby_play_self_test.cpp \
  -o "$TMPDIR/cara-nearby-test" && "$TMPDIR/cara-nearby-test"
```

This covers two-way synthetic envelopes, invalid input, stale generations,
disconnect and queue limits. Physical validation must separately cover local
network permission, discovery, mismatched codes, third peers, guest game
compatibility, backgrounding and link loss. Keep test devices on the same
trusted local network. The operating system chooses the physical link.

### Two local Mac processes

Build the macOS target `cara-nwm-relay-hle-live-test` with
`CARA_SOFTWARE_PRESENTATION=ON` and `CARA_MAC_SDL_DEV_HOST=ON`. The witness
uses AppKit to service MultipeerConnectivity callbacks on the main thread.
Run this command with an existing scratch directory and the built binary.

```sh
python3 -B tools/test_nearby_uds.py "$NWM_HLE_TEST" "$SCRATCH"
```

The runner generates a busy-counter guest and two private profiles. It sends
a fresh pairing code through stdin. The test driver invokes the emulated UDS
services while the guest runs. Both processes passed beacon discovery, assignment
of node 2, 512-byte payload verification in each direction, rejection of a
spoofed node ID, departure events and disconnected-state cleanup. A Nearby
disconnect closes both ends of the two-player session. The host expects zero
remaining nodes. The busy-counter guest is required because Connect needs a
running requester. The sleeping guest used for offline tests cannot replace it.

### Local game checks

Two isolated native Mac processes on one Mac used Nearby and separate game saves.
In New Super Mario Bros. 2 (USA), choose Co-op Play on both, Mario on one
and Luigi on the other. Pick the discovered Mario on Luigi's screen. Mario
reported Luigi's arrival and Start Game opened file selection. A fresh game
reached the opening sequence and World 1 map on both. The host moved right
and entered World 1-1. Both clients showed a timer starting at 500, a jump
triggered only on Mario’s client and then a jump triggered only on Luigi’s
client. The latter captures showed 465 and 464 on the timers. For automated
input on a background SDL window use diagnostic, benchmark and script-only
input together. Without benchmark mode, losing focus releases keyboard input.
This check covers the
native Mac transport and game. It does not establish Mac-to-iPad operation.

Mario Kart 7 (USA) reached a two-player Grand Prix on two Mac processes with
separate profiles and a full cartridge on each. The game uses Download Play
services even with two full copies. The host must exclude itself from client
queries while returning its local node data. Sending the handoff moves the
client to Complete. Only the guest acknowledgement completes the server and
clears the discovery roster. Mario Kart calls EndAccepting after completion.
Accept that transition before normal UDS starts. Rejecting it reproduced a
communication error. Leaving the host in the client list stalled the race.

1. Open Local Multiplayer on both. Create a Room on the host and select it
   on the other client. Confirm both player names before starting.
2. Start on the host. Choose Grand Prix, then Mario and Luigi on the two
   clients. Accept the default karts and Mushroom Cup.
3. At Toad Circuit, accelerate Mario first and Luigi about a second later.
   Verify separate viewpoints, movement and both players on the lower maps.

The two trial captures at host frames 6361 and 6811 and guest frames 6541
and 6901 showed both karts moving on lap 1 and separate items. Client clocks
were not synchronized for these screenshots. This does not certify a full
race, a physical Mac-to-iPad link, or single-copy Download Play. See
[the supported discovery path](download-play-progress.md).
