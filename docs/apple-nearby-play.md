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
and resource transfers. It never falls back to a relay. This mode cannot
exchange ROMs, download a game or start a Download Play client. The DLP guest
services still need separate host discovery, content handling and boot support.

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
