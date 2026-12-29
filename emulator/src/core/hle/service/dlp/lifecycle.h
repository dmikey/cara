// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "core/hle/service/dlp/guest_formats.h"
#include "core/hle/service/dlp/child_transfer.h"
#include "core/hle/kernel/event.h"
#include "core/hle/kernel/shared_memory.h"

namespace Service::DLP {
// Only retained by one live IPC session. Never restore peers from a save.
struct Lifecycle {
    using Client = DLP_Clt_State;
    using Server = DLP_Srvr_State;
    using Mac = Cara::Relay::Mac;
    using Clock = Nearby::Clock;
    std::shared_ptr<Kernel::Event> event;
    std::shared_ptr<Kernel::SharedMemory> memory;
    std::weak_ptr<Network::RelayClient> link;
    u64 generation{};
    DLPNodeInfo local{}, remote{};
    Client client{};
    Server server{};
    Mac address{}, filter{};
    Nearby::Scan scan;
    std::optional<Nearby::ChildTransfer> transfer;
    void OfferChild();
    std::optional<Advertisement> ad;
    std::array<u8,9> passphrase{};
    Clock::time_point next_response{}, join_timeout{};
    u32 nonce{};
    u8 child_index{}, channel{1};
    bool manual{}, listed{}, sent_passphrase{};

    bool Connected() const;
    bool Send(const Nearby::Bytes& data) const;
    bool Control(u8 type, const void* payload = nullptr, size_t length = 0) const;
    void Receive(Frame data, const Mac& sender);
    enum class Role { Browser, Owner, Host };
    void Handle(Kernel::HLERequestContext& ctx, Role role);
    void Close();
};
}
