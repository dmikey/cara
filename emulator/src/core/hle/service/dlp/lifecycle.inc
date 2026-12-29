// SPDX-License-Identifier: GPL-2.0-or-later
// IPC layouts and state numbers informed by Azahar bfb6fce6, GPL-2.0-or-later.
// Only explicit local hosts may share a validated, unencrypted child package.
#include "core/hle/service/dlp/lifecycle.h"
#include "core/hle/service/dlp/child_advertisement.h"
#include "core/hle/service/nwm/nwm_uds.h"
#include "core/hle/service/nwm/uds_data.h"
#include "common/cia_rom.h"
#include "common/logging/log.h"
#include <random>

namespace Service::DLP {
namespace {
using namespace Nearby;
constexpr ResultCode NoData{ErrorDescription::NoData, ErrorModule::DLP, ErrorSummary::NotFound,
                            ErrorLevel::Status};
constexpr ResultCode BadState{1, ErrorModule::DLP, ErrorSummary::InvalidState, ErrorLevel::Usage};
constexpr ResultCode BadInput{ErrorDescription::InvalidCombination, ErrorModule::DLP,
                              ErrorSummary::InvalidArgument, ErrorLevel::Usage};
}

bool Lifecycle::Connected() const {
    const auto peer = link.lock();
    return peer && peer->IsNearby() && peer->GetStatus().generation == generation;
}

bool Lifecycle::Send(const Nearby::Bytes& data) const {
    auto peer = link.lock();
    if (!peer || !peer->IsNearby() || data.size() > 1478)
        return false;
    Network::RelayClient::Packet packet;
    packet.kind = Cara::Relay::Kind::Data;
    packet.channel = 1;
    packet.destination = Cara::Relay::Broadcast;
    packet.payload = NWM::GenerateDataPayload(data, 1, 0xffff, 1, 0);
    return peer->TrySendForGeneration(packet, generation);
}

bool Lifecycle::Control(u8 type, const void* payload, size_t length) const {
    auto bytes = Nearby::Prefix(nonce);
    bytes.push_back(type);
    if (length) {
        const auto data = static_cast<const u8*>(payload);
        bytes.insert(bytes.end(), data, data + length);
    }
    return Send(bytes);
}

void Lifecycle::Close() {
    if (event && nonce && remote.network_node_id && server == Server::NotInitialized && !scan.Active())
        Control(Leave);
    *this = {};
}

void Lifecycle::OfferChild() {
    if (!Nearby::share_child || !ad || child_index || transfer) {
        Control(Unavailable);
        return;
    }
    auto& system = Core::System::GetInstance();
    auto* loader = dynamic_cast<Loader::AppLoader_NCCH*>(&system.GetAppLoader());
    auto reader = loader ? loader->OpenDownloadPlayRomFS() : nullptr;
    ChildRange range{};
    auto current = reader ? ReadChildMetadata(*reader, system.GetTitleID(), 1, &range)
                          : std::nullopt;
    if (!current || current->title_id != ad->title_id ||
        current->transfer_size != ad->transfer_size || range.length > ChildTransfer::MaxSize) {
        Control(Unavailable);
        return;
    }
    if (range.encrypted) {
        LOG_WARNING(Service_DLP, "Download Play child is encrypted. No content sent.");
        Control(Encrypted);
        return;
    }
    join_timeout = Clock::now() + std::chrono::minutes(3);
    Bytes bytes(range.length);
    if (reader->ReadFile(range.offset, bytes.size(), bytes.data()) != bytes.size() ||
        !FileUtil::IsPlainDlpChild(bytes, ad->title_id) ||
        !transfer.emplace().Offer(link.lock(), address, nonce, ad->title_id, bytes) ||
        !transfer->Pump(Clock::now())) {
        transfer.reset();
        Control(Unavailable);
    }
}

void Lifecycle::Receive(Frame data, const Mac& sender) {
    if (!event || !Connected() || data.size() <= Nearby::PrefixSize ||
        !std::equal(Nearby::Magic.begin(), Nearby::Magic.end(), data.begin()))
        return;
    const auto now = Clock::now();
    const auto epoch = Detail::Read32(data, 4);
    if (!epoch)
        return;
    if (server == Server::Accepting && !remote.network_node_id && data.size() == 16 && ad) {
        if (transfer || now < next_response)
            return;
        const auto frames = Nearby::Respond(*ad, data);
        if (!frames)
            return;
        next_response = now + std::chrono::milliseconds(200);
        nonce = epoch;
        address = sender;
        if (!Control(Identity, local.username.data(), sizeof(local.username)))
            return;
        for (auto& frame : *frames)
            if (!Send(frame))
                return;
        return;
    }
    if (epoch != nonce)
        return;
    const auto body = data.subspan(Nearby::PrefixSize + 1);
    const auto type = data[Nearby::PrefixSize];
    if (server == Server::NotInitialized && client == Client::Scanning) {
        if (filter != Mac{} && filter != Cara::Relay::Broadcast && filter != sender)
            return;
        if (type == Identity && body.size() == sizeof(remote.username)) {
            // A late identity must never relabel a cached or partial title.
            if (!Cara::Relay::Unicast(sender) || (address != Mac{} && address != sender))
                return;
            address = sender;
            remote.network_node_id = 1;
            std::memcpy(remote.username.data(),body.data(),body.size());
        } else if (address == sender && scan.Accept(data, sender, now)) {
            LOG_INFO(Service_DLP, "Nearby child advertisement verified");
            event->Signal();
        }
        return;
    }
    if (sender != address)
        return;
    if (type == RequestChild && body.empty() && server == Server::Accepting &&
        !remote.network_node_id && !transfer) {
        OfferChild();
        return;
    }
    if (type == Leave && body.empty())
        transfer.reset();
    if (type == Leave && body.empty() && server == Server::Complete) {
        remote = {};
        event->Signal();
        return;
    }
    if (type == Leave && body.empty() && server != Server::Complete && client != Client::Complete) {
        remote = {};
        if (server != Server::NotInitialized) {
            client = Client::NotInitialized;
            server = Server::Accepting;
        } else {
            client = Client::Initialized;
            ad.reset();
        }
        nonce = 0;
    } else if (server != Server::NotInitialized) {
        if (type == Join && server == Server::Accepting && !remote.network_node_id &&
            body.size() == sizeof(remote.username)) {
            if (transfer && !transfer->Complete())
                return;
            transfer.reset();
            remote.network_node_id = 2;
            std::memcpy(remote.username.data(),body.data(),body.size());
            client = Client::WaitingForAccept;
            if (!manual && Control(Admit))
                client = Client::Joined;
        } else if (type == HasCopy && body.empty() && server == Server::WaitingForDistribution &&
                   client == Client::Downloading) {
            server = Server::NeedToSendPassphrase;
            client = Client::WaitingForServerReady;
        } else if (type == Received && body.empty() && sent_passphrase &&
                   server == Server::NeedToSendPassphrase) {
            // Acknowledgement ends distribution. The peer can switch to UDS
            // immediately, so waiting for another departure packet can deadlock.
            remote = {};
            server = Server::Complete;
            client = Client::Complete;
        } else {
            return;
        }
    } else if (type == Admit && body.empty() && client == Client::WaitingForAccept) {
        client = Client::Joined;
    } else if (type == ReadyCheck && body.empty() && client == Client::Joined && Control(HasCopy)) {
        client = Client::WaitingForServerReady;
    } else if (type == Launch && body.size() == passphrase.size() &&
               client == Client::WaitingForServerReady && Control(Received)) {
        std::copy(body.begin(),body.end(),passphrase.begin());
        client = Client::Complete;
    } else {
        return;
    }
    event->Signal();
}

void Lifecycle::Handle(Kernel::HLERequestContext& ctx, Role role) {
    const bool hosting = role == Role::Host;
    const bool browser = role == Role::Browser;
    auto* words = ctx.CommandBuffer();
    const IPC::Header header{words[0]};
    const u16 id = header.command_id;
    LOG_DEBUG(Service_DLP, "{} command {} state {}/{}", hosting ? "SRVR" : browser ? "CLNT" : "FKCL", id, static_cast<unsigned>(server), static_cast<unsigned>(client));
    auto result = [&](ResultCode value) {
        IPC::RequestBuilder rb(ctx,id,1,0);
        rb.Push(value);
    };
    auto scalar = [&](u32 value) {
        IPC::RequestBuilder rb(ctx,id,2,0);
        rb.Push(RESULT_SUCCESS);
        rb.Push(value);
    };
    auto buffer = [&](std::vector<u8> bytes) {
        IPC::RequestBuilder rb(ctx,id,1,2);
        rb.Push(RESULT_SUCCESS);
        rb.PushStaticBuffer(std::move(bytes),0);
    };
    // CLNT commands from 11 onward have different meanings from FKCL.
    // Only the status reply is shared. Never route a download into Join.
    if (browser && id > 10 && id != 14)
        return ReplyUnsupported(ctx);
    const bool named = hosting ? id == 15 : !browser && id == 17;
    auto& system = Core::System::GetInstance();
    if (named || id == 1) {
        if (event)
            return result(BadState);
        const unsigned descriptor = header.normal_params_size + 1;
        if ((words[descriptor] != IPC::CopyHandleDesc(2) &&
             words[descriptor] != IPC::MoveHandleDesc(2)) ||
            words[descriptor+1] != 0 || words[descriptor+2] != 1 ||
            !words[1] || !words[2] || words[2] > (hosting ? 15u : 255u))
            return result(BadInput);
        auto block = Kernel::DynamicObjectCast<Kernel::SharedMemory>(ctx.GetIncomingHandle(0));
        auto signal = Kernel::DynamicObjectCast<Kernel::Event>(ctx.GetIncomingHandle(1));
        if (!block || !signal || block->GetSize() != words[1])
            return result(BadInput);
        if (hosting) {
            if (words[4] > 255)
                return result(BadInput);
            child_index = static_cast<u8>(words[4]);
            ad = ReadChildAdvertisement(system, child_index);
            if (!ad)
                return ReplyUnsupported(ctx);
        }
        if (named) {
            std::memcpy(local.username.data(), words+(hosting?7:3), sizeof(local.username));
            auto end = std::find(local.username.begin(), local.username.end(), 0);
            std::fill(end,local.username.end(),0);
        } else if (auto cfg = CFG::GetModule(system)) {
            const auto name = cfg->GetUsername();
            std::copy_n(name.begin(), std::min(name.size(),local.username.size()),local.username.begin());
        }
        local.network_node_id = hosting ? 1 : 2;
        memory = std::move(block);
        event = std::move(signal);
        if (hosting) server = Server::Initialized;
        else client = Client::Initialized;
        return result(RESULT_SUCCESS);
    }
    if (!event)
        return result(BadState);
    if (id == 2) {
        Close();
        return result(RESULT_SUCCESS);
    }
    auto now = Clock::now();
    if ((nonce || (browser && ad)) &&
        (!Connected() || (!hosting && client == Client::WaitingForAccept && now >= join_timeout))) {
        if (hosting && server == Server::Accepting && !remote.network_node_id) {
            // Discovery does not admit a player. A browser can leave after
            // checking compatibility without invalidating the host's IPC session.
            transfer.reset();
            address = {};
            nonce = 0;
            next_response = {};
            LOG_INFO(Service_DLP, "Download Play visitor left before admission");
        } else {
            Close();
            return result(BadState);
        }
    }
    if (hosting && transfer && (!transfer->Pump(now) ||
        (transfer->Complete() && now >= join_timeout))) {
        transfer.reset();
        nonce = 0;
    }
    if (id == 5) {
        auto peer = Network::GetRelaySession();
        if (!peer || !peer->IsNearby())
            return result(NoData);
        if (hosting ? server != Server::Initialized : client != Client::Initialized)
            return result(BadState);
        link = peer;
        generation = peer->GetStatus().generation;
        if (hosting) {
            if (words[2] != 0 && words[2] != 1)
                return ReplyUnsupported(ctx);
            manual = (words[1] & 0xff) != 0;
            server = Server::Accepting;
        } else {
            if (static_cast<u16>(words[1]) != Nearby::Channels)
                return result(BadInput);
            const auto title = (u64{words[3]} << 32) | words[2];
            std::memcpy(filter.data(),words+4,filter.size());
            scan.End();
            const u32 epoch = std::random_device{}() | 1;
            if (!(browser && title == 0 ? scan.BeginAny(epoch) : scan.Begin(epoch, title)))
                return ReplyUnsupported(ctx);
            nonce = epoch;
            ad.reset();
            remote = {};
            address = {};
            listed = false;
            client = Client::Scanning;
            // A browser can wait on the event immediately after StartScan.
            if (browser) {
                const auto query = scan.Poll(now);
                if (!query || !Send(*query)) {
                    scan.End();
                    nonce = 0;
                    client = Client::Initialized;
                    return result(BadState);
                }
            }
        }
        return result(RESULT_SUCCESS);
    }

    if (!hosting && client == Client::Scanning) {
        if (auto query = scan.Poll(now); query && !Send(*query))
            return result(BadState);
    }
    if (id == 6) {
        if (hosting) {
            if (server != Server::Accepting && server != Server::Complete)
                return result(BadState);
            transfer.reset();
            server = Server::Initialized;
        } else {
            if (client != Client::Scanning)
                return result(BadState);
            if (const auto* found = scan.Result(now))
                ad = *found;
            scan.End();
            if (browser)
                nonce = 0; // Ignore late packets once the result is cached.
            client = Client::Initialized;
        }
        return result(RESULT_SUCCESS);
    }
    if (id == (hosting ? 13 : browser ? 14 : 12)) {
        if (hosting && (words[1] != 2 || !remote.network_node_id))
            return result(NoData);
        DLPClientStatus status{};
        status.state = static_cast<u8>(client);
        if (client == Client::Joined || client == Client::WaitingForServerReady ||
            client == Client::Complete || client == Client::Downloading) {
            status.connected = 1;
            status.node_id = 2;
        }
        IPC::RequestBuilder rb(ctx,id,6,0);
        rb.Push(RESULT_SUCCESS);
        rb.PushRaw(status);
        return;
    }
    if ((!hosting && id == 14) || (hosting && id == 12)) {
        const auto node = static_cast<u16>(words[1]);
        if (!node || (node != remote.network_node_id && node != local.network_node_id))
            return result(NoData);
        IPC::RequestBuilder rb(ctx,id,11,0);
        // GetClientInfo reports members, excluding the server itself.
        rb.Push(hosting && node == local.network_node_id ? NoData : RESULT_SUCCESS);
        rb.PushRaw(node == local.network_node_id ? local : remote);
        return;
    }
    if (hosting) {
        switch (id) {
        case 3:
            return scalar(static_cast<u32>(server));
        case 7:
            if (client != Client::Joined || !Control(ReadyCheck))
                return result(BadState);
            server = Server::WaitingForDistribution;
            client = Client::Downloading;
            return result(RESULT_SUCCESS);
        case 8:
            if (server != Server::NeedToSendPassphrase || sent_passphrase ||
                !Control(Launch,words+1,passphrase.size()))
                return result(BadState);
            sent_passphrase = true;
            client = Client::Complete;
            return result(RESULT_SUCCESS);
        case 9:
            if (words[1] != 2 || client != Client::WaitingForAccept || !Control(Admit))
                return result(BadState);
            client = Client::Joined;
            return result(RESULT_SUCCESS);
        case 10:
            if (words[1] != 2 || !remote.network_node_id || !Control(Leave))
                return result(NoData);
            remote = {};
            client = Client::NotInitialized;
            nonce = 0;
            return result(RESULT_SUCCESS);
        case 11: {
            if (words[1] > 15 || words[3] != 0 ||
                (words[2] != IPC::MappedBufferDesc(words[1]*2,IPC::W) &&
                 words[2] != IPC::MappedBufferDesc(words[1]*2,IPC::RW)))
                return result(BadInput);
            auto& out = ctx.GetMappedBuffer(0);
            const u16_le node = 2;
            const bool present = remote.network_node_id == 2;
            if (present && words[1]) out.Write(&node,0,sizeof(node));
            IPC::RequestBuilder rb(ctx,id,2,2);
            rb.Push(RESULT_SUCCESS);
            rb.Push<u32>(present ? 1 : 0);
            rb.PushMappedBuffer(out);
            return;
        }
        default:
            return ReplyUnsupported(ctx);
        }
    }
    const auto* found = scan.Active() ? scan.Result(now) : (ad ? &*ad : nullptr);
    Mac wanted{};
    if (id == 7 || id == 8 || id == 10 || id == 11) {
        std::memcpy(wanted.data(),words+1,wanted.size());
        if (!found || wanted != address)
            return result(NoData);
    }
    switch (id) {
    case 4:
        return scalar(Nearby::Channels);
    case 7: {
        DLPServerInfo info{};
        info.mac_addr = address;
        info.max_clients = 2;
        info.clients_joined = 1;
        info.node_info[0] = remote;
        info.signal_strength = DLPSignalStrength::Strong;
        info.unk5 = 6;
        return buffer(info.ToBuffer());
    }
    case 8:
    case 9: {
        if (id == 9 && static_cast<u8>(words[1]) == 1)
            listed = false;
        if (!found || (id == 9 && listed))
            return result(NoData);
        DLPTitleInfo info{};
        info.mac_addr = address;
        info.unique_id = static_cast<u32>(found->title_id) >> 8;
        info.size = found->transfer_size;
        std::copy(found->name.begin(),found->name.end(),info.title_short.begin());
        std::copy(found->description.begin(),found->description.end(),info.title_long.begin());
        std::copy(found->tiled_icon.begin(),found->tiled_icon.end(),info.icon.begin());
        if (id == 9) listed = true;
        return buffer(info.ToBuffer());
    }
    case 10:
        if (!browser)
            return ReplyUnsupported(ctx);
        scan.Forget();
        listed = false;
        ad.reset();
        address = {};
        remote = {};
        return result(RESULT_SUCCESS);
    case 11: {
        const auto title = (u64{words[4]} << 32) | words[3];
        if (client != Client::Initialized || title != found->title_id)
            return result(BadState);
        // FKCL means both peers have their own copy. CLNT distribution remains unsupported.
        const auto owned = ReadChildAdvertisement(system);
        if (!owned || owned->title_id != title || owned->transfer_size != found->transfer_size)
            return result(NoData);
        if (!Control(Join,local.username.data(),sizeof(local.username)))
            return result(BadState);
        client = Client::WaitingForAccept;
        join_timeout = now + std::chrono::seconds(30);
        return result(RESULT_SUCCESS);
    }
    case 13: {
        if (words[1] < 2 || words[1] > 16 || !remote.network_node_id || !ad)
            return result(BadState);
        std::vector<u8> nodes(words[1]*2);
        nodes[0] = 1;
        nodes[2] = 2;
        IPC::RequestBuilder rb(ctx,id,2,2);
        rb.Push(RESULT_SUCCESS);
        rb.Push<u32>(2);
        rb.PushStaticBuffer(std::move(nodes),0);
        return;
    }
    case 15: {
        if (client != Client::Complete)
            return result(BadState);
        IPC::RequestBuilder rb(ctx,id,4,0);
        rb.Push(RESULT_SUCCESS);
        std::array<u8,12> padded{};
        std::copy(passphrase.begin(),passphrase.end(),padded.begin());
        rb.PushRaw(padded);
        return;
    }
    case 16:
        if (remote.network_node_id) Control(Leave);
        client = Client::Initialized;
        remote = {};
        ad.reset();
        nonce = 0;
        return result(RESULT_SUCCESS);
    default:
        return ReplyUnsupported(ctx);
    }
}
} // namespace Service::DLP

