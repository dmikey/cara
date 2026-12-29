// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "network/relay_session.h"

namespace Network::Detail {
inline bool ValidNearbyConfig(const RelayClient::Config& config) {
    return (config.endpoint == "cara-nearby://host" || config.endpoint == "cara-nearby://join") &&
           config.room.size() == 12 && config.room.find_first_not_of("0123456789") == std::string::npos &&
           config.password.empty() && config.game_hash.empty() && config.game_version.empty() &&
           config.title_id.empty();
}

// Never pass untrusted Multipeer bytes to Feed: membership is decided locally.
inline bool AdmitNearby(RelaySession& wire, bool host) {
    if (wire.status.state != RelayClient::State::Connecting || wire.welcomed) return false;
    wire.peer_id = host ? 1 : 2;
    wire.admitted.insert(host ? 2 : 1);
    wire.welcomed = true;
    wire.status.state = RelayClient::State::Connected;
    return true;
}
inline bool ReceiveNearby(RelaySession& wire, const std::uint8_t* bytes, std::size_t count) {
    if (wire.status.state != RelayClient::State::Connected || wire.admitted.size() != 1 ||
        count < Cara::Relay::HeaderSize || count > Cara::Relay::MaxOpaque) return false;
    RelaySession::Bytes body(8, 0);
    body.back() = static_cast<std::uint8_t>(*wire.admitted.begin());
    body.insert(body.end(), bytes, bytes + count);
    return wire.Handle(3, body);
}
}
