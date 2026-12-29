// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <memory>
#include "core/hle/service/dlp/nearby_session.h"

namespace Service::DLP::Nearby {

// CDT v1 uses a separate unicast data envelope. The authenticated Nearby session
// supplies peer admission. Neither this marker nor the CRC authenticates data.
inline constexpr std::array<std::uint8_t, 4> TransferMagic{'C', 'D', 'T', 1};

inline bool IsTransferPacket(const Packet& packet) {
    const auto& p = packet.payload;
    return packet.kind == Cara::Relay::Kind::Data && packet.channel == 1 &&
           Cara::Relay::Unicast(packet.destination) && Cara::Relay::Valid(packet) &&
           p.size() >= DataOffset + TransferMagic.size() && Cara::Relay::BE(p, 6) == 0x876d &&
           p[10] == 0 && p[11] == 0 && p[15] == 1 && p[16] == 0 && p[17] == 0 &&
           std::equal(TransferMagic.begin(), TransferMagic.end(), p.begin() + DataOffset);
}

// One instance per foreground IPC session. No callbacks, persistent state, I/O
// or installation. Supply a fresh scan nonce and an already admitted peer.
class ChildTransfer {
public:
    using Client = Network::RelayClient;
    using Mac = Client::Mac;
    static constexpr std::uint32_t MaxSize = 64U * 1024 * 1024;
    static constexpr std::uint32_t ChunkSize = 1400;
    static constexpr std::uint32_t Window = 16;
    static constexpr auto Retry = std::chrono::milliseconds(250);
    static constexpr unsigned MaxRetries = 20;
    static constexpr auto StallTimeout = Retry * (MaxRetries + 1);
    enum class State { Idle, Listening, Pending, Offering, Sending, Receiving, Done, Cancelled, Failed };
    enum class Error {
        None, Protocol, Integrity, SessionLost, OfferTimeout, Stalled,
        CompletionUnconfirmed, LocalCancel, PeerCancel
    };
    struct Progress {
        State state;
        std::uint32_t transferred, total, retries;
        Error error;
    };

    bool Offer(const std::shared_ptr<Client>& session, Mac peer, std::uint32_t nonce,
               std::uint64_t title, Frame bytes) {
        if (bytes.empty() || bytes.size() > MaxSize || !Bind(session, peer, nonce, title))
            return false;
        host = true;
        size = static_cast<std::uint32_t>(bytes.size());
        buffer.assign(bytes.begin(), bytes.end());
        checksum = crc32(0, buffer.data(), size);
        state = State::Offering;
        return true;
    }

    bool Listen(const std::shared_ptr<Client>& session, Mac peer, std::uint32_t nonce,
                std::uint64_t title) {
        if (!Bind(session, peer, nonce, title))
            return false;
        state = State::Listening;
        return true;
    }

    // No allocation based on the offer until the caller has checked Size()
    // against trusted local policy and explicitly accepted.
    bool Accept() {
        if (state != State::Pending || !Check())
            return false;
        buffer.resize(size);
        state = State::Receiving;
        progress = true;
        reply = true;
        return true;
    }

    void Reset() { *this = {}; }
    bool Pending() const { return state == State::Pending; }
    bool Cancelled() const { return state == State::Cancelled; }
    bool Failed() const { return state == State::Failed || Cancelled(); }
    bool Complete() const { return state == State::Done; }
    std::uint32_t Size() const { return size; }
    Frame Data() const { return !host && Complete() ? Frame(buffer) : Frame{}; }

    // Host counts acknowledged bytes. Receiver counts the contiguous prefix.
    // A progress count alone never authorizes consumers to access the data.
    std::uint32_t Transferred() const { return std::min(size, base * ChunkSize); }
    Progress GetProgress() const {
        return {state, Transferred(), size, total_retries, error};
    }

    // Foreground worker only. Local cancellation always frees the payload. A
    // peer notification is best effort; if blocked, another Cancel() retries
    // it without resurrecting the stream. Completion wins a late cancellation.
    bool Cancel() {
        if (state == State::Idle || Complete() || state == State::Failed)
            return false;
        if (!Cancelled()) {
            notify_cancel = host ? offered : size != 0;
            Stop(Error::LocalCancel);
        }
        if (notify_cancel && Send(Op::Cancel, 0))
            notify_cancel = false;
        return true;
    }

    bool Receive(const Packet& packet) {
        if (!Check() || packet.transmitter != remote || packet.destination != local ||
            !IsTransferPacket(packet))
            return false;
        const auto& p = packet.payload;
        if (Cara::Relay::BE(p, 18) != (host ? 1 : 2) || Cara::Relay::BE(p, 20) != (host ? 2 : 1))
            return false;
        const auto body = Frame(p).subspan(DataOffset);
        if (body.size() < Header || Detail::Read32(body, 5) != epoch ||
            Detail::Read32(body, 9) != child >> 32 ||
            Detail::Read32(body, 13) != static_cast<std::uint32_t>(child))
            return false;
        const auto op = static_cast<Op>(body[4]);
        const auto length = Detail::Read32(body, 17);
        const auto crc = Detail::Read32(body, 21);
        const auto index = Detail::Read32(body, 25);
        const auto data = body.subspan(Header);
        if (op == Op::Cancel) {
            if (!data.empty() || index || !size || length != size || crc != checksum)
                return false;
            if (!Complete())
                Stop(Error::PeerCancel);
            return true;
        }
        if (op != Op::Chunk && !data.empty())
            return Fail();
        if (state == State::Listening) {
            if (op != Op::Offer)
                return false;
            if (!length || length > MaxSize || index)
                return Fail();
            size = length;
            checksum = crc;
            state = State::Pending;
            return true;
        }
        if (length != size || crc != checksum)
            return Fail();
        if (host) {
            if (op == Op::Accept && !index && offered) {
                if (state == State::Offering) {
                    state = State::Sending;
                    progress = true;
                }
                return true;
            }
            if (op != Op::Ack || state == State::Offering || !index || index > sent)
                return false;
            if (index > base) {
                base = index;
                progress = true;
                if (base == Chunks()) {
                    state = State::Done;
                    Bytes{}.swap(buffer); // no further retransmissions needed
                }
            }
            return true;
        }
        if (op == Op::Offer) {
            if (index)
                return Fail();
            if (state != State::Pending)
                reply = true;
            return true;
        }
        if (op != Op::Chunk || state == State::Pending)
            return false;
        if (index >= Chunks() || data.size() != Slice(index).size())
            return Fail();
        if (index >= base + Window)
            return false;
        auto dst = Slice(index);
        if (index < base || (received & (1U << (index - base)))) {
            if (!std::equal(data.begin(), data.end(), dst.begin()))
                return Fail(Error::Integrity);
        } else {
            const auto previous = base;
            std::copy(data.begin(), data.end(), dst.begin());
            received |= 1U << (index - base);
            while (received & 1U) {
                ++base;
                received >>= 1;
                progress = true;
            }
            if (base == Chunks()) {
                if (crc32(0, buffer.data(), size) != checksum) {
                    base = previous;
                    return Fail(Error::Integrity);
                }
                state = State::Done;
            }
        }
        // Coalesce contiguous acknowledgements. Always answer a duplicate
        // after completion so a lost final ACK cannot strand the sender.
        reply = true;
        if (Complete())
            Reply();
        return !Failed();
    }

    // Call on both ends, even when the receiver has completed but a reply is
    // queued. Timeouts measure forward progress, never incoming packet volume.
    bool Pump(Clock::time_point now) {
        if (!Check())
            return false;
        if (progress || !started) {
            progress = false;
            started = true;
            last = now;
            retry_at = now + Retry;
        }
        if (state == State::Done || state == State::Receiving) {
            if (!Complete() && now - last >= StallTimeout)
                return Fail(Error::Stalled);
            // A lost Accept or intermediate ACK should not require the host
            // to replay an entire window. Re-advertise only during a stall.
            if (!Complete() && now >= retry_at) {
                retry_at = now + Retry;
                ++total_retries;
                reply = true;
            }
            if (reply)
                Reply();
            return !Failed();
        }
        if (state == State::Offering || state == State::Listening || state == State::Pending) {
            if (now - last >= std::chrono::seconds(30))
                return Fail(Error::OfferTimeout);
            if (state == State::Offering && (!offered || now >= retry_at)) {
                if (Send(Op::Offer, 0)) {
                    if (offered)
                        ++total_retries;
                    offered = true;
                    retry_at = now + std::chrono::seconds(1);
                }
            }
            return !Failed();
        }
        if (now - last >= StallTimeout)
            return Fail(sent == Chunks() ? Error::CompletionUnconfirmed : Error::Stalled);
        if (now >= retry_at) {
            ++total_retries;
            cursor = base;
            retry_at = now + Retry;
        }
        cursor = std::max(cursor, base);
        const auto end = std::min(Chunks(), base + Window);
        while (cursor < end && Send(Op::Chunk, cursor)) {
            ++cursor;
            sent = std::max(sent, cursor);
        }
        return !Failed();
    }

private:
    enum class Op : std::uint8_t { Offer = 1, Accept, Chunk, Ack, Cancel };
    // CDT1 | op | nonce | child title | size | whole-body CRC32 | chunk index
    // or cumulative next expected index. All numeric fields are big endian.
    static constexpr std::size_t Header = 29;
    static_assert(ChunkSize + Header <= 0x5c6 && Window <= 32);
    State state{};
    Error error{};
    std::weak_ptr<Client> link;
    Mac local{}, remote{};
    std::uint64_t generation{}, child{};
    std::uint32_t epoch{}, size{}, checksum{}, base{}, sent{}, cursor{}, received{}, total_retries{};
    bool host{}, offered{}, reply{}, started{}, progress{}, notify_cancel{};
    Clock::time_point last{}, retry_at{};
    Bytes buffer;

    bool Bind(const std::shared_ptr<Client>& session, Mac peer, std::uint32_t nonce,
              std::uint64_t title) {
        if (state != State::Idle || !session || !nonce || title >> 32 != 0x00040001 ||
            (title & 15) || !Cara::Relay::Unicast(peer))
            return false;
        const auto status = session->GetStatus();
        const auto address = session->GetLocalMac();
        if (status.state != Client::State::Connected || !session->IsNearby() ||
            !Cara::Relay::Unicast(address) || address == peer ||
            status.generation != session->GetStatus().generation)
            return false;
        generation = status.generation;
        link = session;
        local = address;
        remote = peer;
        epoch = nonce;
        child = title;
        return true;
    }
    void Stop(Error reason) {
        state = State::Cancelled;
        error = reason;
        reply = false;
        Bytes{}.swap(buffer);
    }
    bool Fail(Error reason = Error::Protocol) {
        state = State::Failed;
        error = reason;
        Bytes{}.swap(buffer);
        return false;
    }
    bool Connected() const {
        const auto session = link.lock();
        if (!session || !session->IsNearby() || session->GetLocalMac() != local)
            return false;
        const auto status = session->GetStatus();
        return status.state == Client::State::Connected && status.generation == generation;
    }
    bool Check() {
        if (state == State::Idle || Failed())
            return false;
        return Connected() || Fail(Error::SessionLost);
    }
    std::uint32_t Chunks() const { return (size + ChunkSize - 1) / ChunkSize; }
    std::span<std::uint8_t> Slice(std::uint32_t index) {
        const auto offset = index * ChunkSize;
        return std::span(buffer).subspan(offset, std::min(ChunkSize, size - offset));
    }
    void Reply() {
        if (Send(base ? Op::Ack : Op::Accept, base))
            reply = false;
    }
    bool Send(Op op, std::uint32_t index) {
        if (op == Op::Cancel ? !Connected() : !Check())
            return false;
        auto session = link.lock();
        if (!session || session->GetStatus().tx_queued >= Client::MaxQueuePackets / 2)
            return false;
        Packet packet{Cara::Relay::Kind::Data, 1, local, remote, {}};
        auto& p = packet.payload;
        const auto length = static_cast<std::uint16_t>(14 + Header +
            (op == Op::Chunk ? Slice(index).size() : 0));
        const auto put = [&](std::uint64_t value, unsigned count) {
            while (count)
                p.push_back(static_cast<std::uint8_t>(value >> (8 * --count)));
        };
        p.reserve(length + 8);
        p = {0xaa, 0xaa, 3, 0, 0, 0, 0x87, 0x6d};
        put(length, 2);
        put(0, 2);
        put(length - 4, 2);
        put(1, 2);
        put(0, 2);
        put(host ? 2 : 1, 2);
        put(host ? 1 : 2, 2);
        p.insert(p.end(), TransferMagic.begin(), TransferMagic.end());
        p.push_back(static_cast<std::uint8_t>(op));
        put(epoch, 4);
        put(child, 8);
        put(size, 4);
        put(checksum, 4);
        put(index, 4);
        if (op == Op::Chunk) {
            const auto bytes = Slice(index);
            p.insert(p.end(), bytes.begin(), bytes.end());
        }
        if (session->TrySendForGeneration(packet, generation))
            return true;
        // Distinguish transient backpressure from generation rollover at enqueue.
        Check();
        return false;
    }
};
} // namespace Service::DLP::Nearby
