// Copyright 2016 Citra Emulator Project
// Licensed under GPLv2 or any later version
// Refer to the license.txt file included.

#pragma once

#include "core/hle/service/service.h"
#include "core/hle/service/dlp/lifecycle.h"

namespace Service::DLP {

class DLP_FKCL final : public ServiceFramework<DLP_FKCL> {
public:
    DLP_FKCL();
    ~DLP_FKCL() = default;

    void Receive(Frame data, const Cara::Relay::Mac& sender) { session.Receive(data, sender); }
    void ClientDisconnected(std::shared_ptr<Kernel::ServerSession> peer) override {
        session.Close();
        Kernel::SessionRequestHandler::ClientDisconnected(std::move(peer));
    }

private:
    Lifecycle session;
    void Dispatch(Kernel::HLERequestContext& ctx);

    SERVICE_SERIALIZATION_SIMPLE
};

} // namespace Service::DLP

BOOST_CLASS_EXPORT_KEY(Service::DLP::DLP_FKCL)
