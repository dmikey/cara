// Copyright 2016 Citra Emulator Project
// Licensed under GPLv2 or any later version
// Refer to the license.txt file included.

#pragma once

#include "core/hle/service/service.h"
#include "core/hle/service/dlp/lifecycle.h"

namespace Service::DLP {

class DLP_SRVR final : public ServiceFramework<DLP_SRVR> {
public:
    DLP_SRVR();
    ~DLP_SRVR() = default;

    void Receive(Frame data, const Cara::Relay::Mac& sender) { session.Receive(data, sender); }
    void ReceiveChildPacket(const Nearby::Packet& packet) {
        if (session.transfer && session.transfer->Receive(packet))
            session.transfer->Pump(Nearby::Clock::now());
    }
    void ClientDisconnected(std::shared_ptr<Kernel::ServerSession> peer) override {
        session.Close();
        Kernel::SessionRequestHandler::ClientDisconnected(std::move(peer));
    }

private:
    Lifecycle session;
    void Dispatch(Kernel::HLERequestContext& ctx);

    void IsChild(Kernel::HLERequestContext& ctx);

    SERVICE_SERIALIZATION_SIMPLE
};

} // namespace Service::DLP

BOOST_CLASS_EXPORT_KEY(Service::DLP::DLP_SRVR)
