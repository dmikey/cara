// SPDX-License-Identifier: GPL-2.0-or-later
// Synthetic in-memory peers only. No connection, files, title keys or emulator.
#include <cassert>
#include <cstdio>
#include <deque>
#include "network/nearby_play.h"
#include "core/hle/service/dlp/child_transfer.h"

namespace {
using namespace Service::DLP::Nearby;
using namespace std::chrono_literals;
using Mac = Cara::Relay::Mac;
constexpr Mac A{2, 1, 2, 3, 4, 5}, B{2, 6, 7, 8, 9, 10}, C{2, 7, 7, 7, 7, 7};
constexpr std::uint64_t Title = 0x0004000100012300ULL;
constexpr std::uint32_t Epoch = 42;

struct Peer final : Network::RelayClient {
    explicit Peer(Mac addr) : address(addr) {
        status.state = State::Connected;
        status.generation = addr == A ? 11 : 22;
    }
    bool Connect(Config) override { assert(false); return false; }
    void Disconnect() override { status.state = State::Disconnected; }
    bool IsNearby() const override { return nearby; }
    Status GetStatus() const override { return status; }
    Mac GetLocalMac() const override { return address; }
    bool TrySend(const Packet&) override { assert(false); return false; }
    bool TrySendForGeneration(const Packet& p, std::uint64_t generation) override {
        ++attempts;
        if (race)
            ++status.generation;
        if (status.generation != generation || blocked)
            return false;
        assert(nearby && status.state == State::Connected);
        assert(p.transmitter == address && IsTransferPacket(p));
        assert(p.payload.size() <= DataOffset + 1478);
        const auto encoded = Cara::Relay::Encode(p);
        assert(encoded);
        auto wire = Cara::Relay::Decode(*encoded);
        assert(wire && wire->payload == p.payload);
        queue.push_back(std::move(*wire));
        return true;
    }
    std::vector<ReceivedPacket> Drain(std::size_t) override { assert(false); return {}; }
    Packet Pop() {
        assert(!queue.empty());
        auto p = std::move(queue.front());
        queue.pop_front();
        return p;
    }
    Mac address;
    Status status{};
    bool nearby = true, blocked = false, race = false;
    unsigned attempts{};
    std::deque<Packet> queue;
};

struct Fixture {
    std::shared_ptr<Peer> a = std::make_shared<Peer>(A), b = std::make_shared<Peer>(B);
    ChildTransfer tx, rx;
    Clock::time_point now{};
    Bytes data;
    explicit Fixture(std::size_t count = 3100) : data(count) {
        for (std::size_t i = 0; i < count; ++i)
            data[i] = static_cast<std::uint8_t>((i * 7) ^ (i >> 8));
        assert(tx.Offer(a, B, Epoch, Title, data));
        assert(rx.Listen(b, A, Epoch, Title));
        assert(!rx.Accept() && !rx.Pending() && !rx.Size() && rx.Data().empty());
        assert(rx.Pump(now) && tx.Pump(now) && a->queue.size() == 1);
    }
    void Start() {
        auto offer = a->Pop();
        assert(rx.Receive(offer) && rx.Pending() && rx.Size() == data.size());
        assert(rx.Receive(offer) && rx.Pump(now) && b->queue.empty());
        assert(rx.Accept() && !rx.Accept() && !rx.Pending());
        assert(rx.Pump(now) && b->queue.size() == 1);
        assert(tx.Receive(b->Pop()) && tx.Pump(now));
    }
    void Verify() {
        assert(tx.Complete() && rx.Complete() && !tx.Failed() && !rx.Failed());
        assert(tx.Data().empty() && std::ranges::equal(rx.Data(), data));
        assert(tx.Transferred() == data.size() && rx.Transferred() == data.size());
        assert(tx.GetProgress().state == ChildTransfer::State::Done);
        assert(rx.GetProgress().error == ChildTransfer::Error::None);
    }
};

void Normal(std::size_t count) {
    Fixture t(count);
    t.Start();
    for (unsigned i = 0; !t.tx.Complete() && i < 100; ++i) {
        assert(!t.a->queue.empty() && t.a->queue.size() <= ChildTransfer::Window);
        while (!t.a->queue.empty())
            assert(t.rx.Receive(t.a->Pop()));
        assert(t.rx.Pump(t.now));
        while (!t.b->queue.empty())
            assert(t.tx.Receive(t.b->Pop()));
        t.now += 10ms;
        assert(t.tx.Pump(t.now));
    }
    t.Verify();
    t.rx.Reset();
    assert(!t.rx.Complete() && t.rx.Size() == 0 && t.rx.Data().empty());
}

void LossAndBackpressure() {
    Fixture t;
    auto offer = t.a->Pop();
    assert(t.rx.Receive(offer) && t.rx.Accept() && t.rx.Pump(t.now));
    t.b->Pop(); // lose accept
    t.now += 1s;
    assert(t.tx.Pump(t.now) && t.rx.Receive(t.a->Pop()));
    assert(t.rx.Pump(t.now) && t.tx.Receive(t.b->Pop()));
    t.a->status.tx_queued = Peer::MaxQueuePackets / 2;
    const auto previous = t.a->attempts;
    assert(t.tx.Pump(t.now) && t.a->attempts == previous);
    t.a->status.tx_queued = 0;
    t.a->blocked = true;
    assert(t.tx.Pump(t.now) && t.a->queue.empty());
    t.a->blocked = false;
    assert(t.tx.Pump(t.now) && t.a->queue.size() == 3);
    auto first = t.a->Pop();
    t.a->Pop(); // lose middle
    auto last = t.a->Pop();
    assert(t.rx.Receive(last) && t.rx.Receive(last) && t.rx.Receive(first));
    assert(t.rx.Data().empty() && t.rx.Pump(t.now));
    assert(t.tx.Receive(t.b->Pop()) && t.tx.Pump(t.now));
    assert(t.a->queue.empty());
    t.now += 250ms;
    assert(t.tx.Pump(t.now) && t.a->queue.size() == 2);
    t.b->blocked = true;
    assert(t.rx.Receive(t.a->Pop()) && t.rx.Complete() && t.b->queue.empty());
    t.b->blocked = false;
    assert(t.rx.Pump(t.now));
    t.b->Pop(); // lose final ACK
    t.a->Pop();
    assert(!t.tx.Complete());
    t.now += 250ms;
    assert(t.tx.Pump(t.now));
    assert(t.rx.Receive(t.a->Pop()) && t.b->queue.size() == 1);
    assert(t.tx.Receive(t.b->Pop()));
    t.Verify();
    last.payload.back() ^= 1;
    assert(!t.rx.Receive(last) && t.rx.Failed() && t.rx.Data().empty());
}

void Admission() {
    Fixture t;
    auto offer = t.a->Pop();
    auto wrong = offer;
    wrong.transmitter = C;
    assert(!t.rx.Receive(wrong));
    wrong = offer;
    wrong.destination = Cara::Relay::Broadcast;
    assert(!IsTransferPacket(wrong) && !t.rx.Receive(wrong));
    wrong.destination = C;
    assert(!t.rx.Receive(wrong));
    wrong = offer;
    wrong.payload[DataOffset + 5] ^= 1;
    assert(!t.rx.Receive(wrong));
    wrong = offer;
    wrong.payload[DataOffset + 10] ^= 1;
    assert(!t.rx.Receive(wrong));
    wrong = offer;
    wrong.payload[DataOffset + 2] = 'P';
    assert(!IsTransferPacket(wrong) && !t.rx.Receive(wrong));
    for (std::size_t n = 0; n < offer.payload.size(); ++n) {
        wrong = offer;
        wrong.payload.resize(n);
        assert(!t.rx.Receive(wrong));
    }
    assert(!t.rx.Pending() && !t.rx.Failed() && t.rx.Size() == 0);
    assert(t.rx.Receive(offer));
    wrong = offer;
    wrong.payload[DataOffset + 24] ^= 1;
    assert(!t.rx.Receive(wrong) && t.rx.Failed() && !t.rx.Accept());
    ChildTransfer other;
    assert(!other.Listen(t.b, A, 0, Title));
    assert(!other.Listen(t.b, A, Epoch, Title ^ 1));
    assert(!other.Listen(t.b, B, Epoch, Title));
    assert(!other.Listen(t.b, Cara::Relay::Broadcast, Epoch, Title));
    assert(!other.Offer(t.a, B, Epoch, Title, {}));
    t.a->nearby = false;
    assert(!other.Offer(t.a, B, Epoch, Title, t.data));
    assert(!t.tx.Pump(t.now) && t.tx.Failed());
    t.b->Disconnect();
    assert(!other.Listen(t.b, A, Epoch, Title));
}

void NearbyWire() {
    // Exercise the same single-member admission, generation check, frame
    // wrapper and transport drain used by the local Apple adapter.
    using namespace Network::Detail;
    RelaySession host(A), guest(B);
    host.Begin();
    guest.Begin();
    assert(AdmitNearby(host, true));
    Fixture t(5601);
    const auto deliver = [](Peer& endpoint, RelaySession& from, RelaySession& to,
                            ChildTransfer& receiver) {
        while (!endpoint.queue.empty()) {
            auto packet = endpoint.Pop();
            assert(from.SendForGeneration(packet, from.status.generation));
            const auto& frame = from.outgoing.front();
            assert(ReceiveNearby(to, frame.data() + 5, frame.size() - 5));
            from.tx_bytes -= frame.size();
            from.outgoing.pop_front();
            const auto incoming = to.Drain();
            assert(incoming.size() == 1 && incoming.front().source_id == from.peer_id);
            assert(receiver.Receive(incoming.front().packet));
        }
    };
    const auto raw = Cara::Relay::Encode(t.a->queue.front());
    assert(raw && !ReceiveNearby(guest, raw->data(), raw->size()));
    assert(AdmitNearby(guest, false));
    deliver(*t.a, host, guest, t.rx);
    assert(t.rx.Pending() && t.rx.Accept() && t.rx.Pump(t.now));
    deliver(*t.b, guest, host, t.tx);
    assert(t.tx.Pump(t.now));
    deliver(*t.a, host, guest, t.rx);
    deliver(*t.b, guest, host, t.tx);
    t.Verify();
}

void ProgressAndRecovery() {
    using State = ChildTransfer::State;
    using Error = ChildTransfer::Error;
    Fixture t;
    assert(t.tx.GetProgress().state == State::Offering && t.tx.Transferred() == 0);
    assert(t.rx.GetProgress().state == State::Listening && !t.rx.GetProgress().total);
    assert(t.rx.Receive(t.a->Pop()));
    assert(t.rx.GetProgress().state == State::Pending && t.rx.GetProgress().total == 3100);
    assert(t.rx.Accept() && t.rx.Pump(t.now));
    t.b->Pop(); // lost acceptance; retry without waiting for a new offer
    t.now += 249ms;
    assert(t.rx.Pump(t.now) && t.b->queue.empty());
    t.now += 1ms;
    assert(t.rx.Pump(t.now) && t.rx.GetProgress().retries == 1);
    assert(t.tx.Receive(t.b->Pop()) && t.tx.Pump(t.now));
    assert(t.tx.GetProgress().state == State::Sending && t.tx.Transferred() == 0);
    const auto first = t.a->Pop();
    const auto second = t.a->Pop();
    const auto last = t.a->Pop();
    assert(t.rx.Receive(second) && t.rx.Receive(second) && !t.rx.Transferred());
    assert(t.rx.Receive(first) && t.rx.Transferred() == 2800 && t.rx.Data().empty());
    assert(t.rx.Pump(t.now));
    const auto ack = t.b->Pop();
    assert(t.tx.Receive(ack) && t.tx.Transferred() == 2800);
    assert(t.tx.Receive(ack) && t.tx.Transferred() == 2800);
    assert(t.tx.Pump(t.now));
    assert(t.rx.Receive(last) && t.rx.Transferred() == 3100);
    t.b->Pop(); // lose all final acknowledgements
    assert(t.rx.Complete() && !t.tx.Complete());
    assert(!t.rx.Cancel() && t.rx.Complete());
    assert(!t.tx.Pump(t.now + ChildTransfer::StallTimeout));
    assert(t.tx.Failed() && t.tx.GetProgress().error == Error::CompletionUnconfirmed);
    assert(t.tx.Transferred() == 2800 && !t.tx.Cancel());
    assert(std::ranges::equal(t.rx.Data(), t.data));
    t.tx.Reset();
    assert(t.tx.GetProgress().state == State::Idle && !t.tx.Transferred());
    assert(t.tx.GetProgress().error == Error::None && !t.tx.Cancel());
}

void Cancellation() {
    using Error = ChildTransfer::Error;
    {
        Fixture t;
        assert(t.rx.Receive(t.a->Pop()));
        assert(t.rx.Cancel() && t.rx.Cancelled() && t.rx.Failed() && !t.rx.Accept());
        assert(t.rx.GetProgress().error == Error::LocalCancel);
        assert(t.rx.Cancel() && t.b->queue.size() == 1);
        auto cancel = t.b->Pop();
        auto wrong = cancel;
        wrong.transmitter = C;
        assert(!t.tx.Receive(wrong) && !t.tx.Failed());
        wrong = cancel;
        wrong.payload[DataOffset + 24] ^= 1;
        assert(!t.tx.Receive(wrong) && !t.tx.Failed());
        assert(t.tx.Receive(cancel) && t.tx.Cancelled() && !t.tx.Pump(t.now));
        assert(t.tx.GetProgress().error == Error::PeerCancel);
        assert(t.tx.Cancel() && t.a->queue.empty()); // no echo
        t.tx.Reset();
        assert(t.tx.Offer(t.a, B, Epoch + 1, Title, t.data));
        assert(!t.tx.Receive(cancel) && !t.tx.Cancelled());
    }
    {
        Fixture t;
        t.Start();
        assert(t.rx.Receive(t.a->Pop()));
        t.b->blocked = true;
        assert(t.rx.Cancel() && t.rx.Cancelled() && t.rx.Data().empty());
        assert(!t.rx.Receive(t.a->Pop()) && t.rx.Transferred() == 1400);
        assert(t.b->queue.empty());
        t.b->blocked = false;
        assert(t.rx.Cancel() && t.b->queue.size() == 1);
        assert(t.tx.Receive(t.b->Pop()) && t.tx.Cancelled());
        assert(!t.tx.Pump(t.now) && !t.rx.Pump(t.now));
    }
    {
        Fixture t;
        t.Start();
        assert(t.tx.Cancel() && t.tx.Cancelled());
        assert(t.rx.Receive(t.a->queue.back()) && t.rx.Cancelled());
        assert(!t.rx.Receive(t.a->Pop()) && !t.rx.Transferred());
        assert(t.rx.GetProgress().error == Error::PeerCancel);
    }
    {
        Fixture t(1);
        t.Start();
        assert(t.rx.Receive(t.a->Pop()) && t.rx.Complete());
        assert(t.tx.Cancel()); // completion and cancellation crossed on the wire
        assert(t.rx.Receive(t.a->Pop()) && t.rx.Complete());
        assert(!t.tx.Receive(t.b->Pop()) && t.tx.Cancelled());
        assert(std::ranges::equal(t.rx.Data(), t.data));
    }
    {
        Fixture t;
        t.Start();
        t.b->status.generation++;
        assert(t.rx.Cancel() && t.rx.Cancelled() && t.b->queue.empty());
    }
    {
        Fixture t;
        assert(t.rx.Cancel() && t.b->queue.empty()); // no offer seen
        assert(!t.rx.Receive(t.a->Pop()) && !t.rx.Pending());
    }
}

void NoProgress() {
    using Error = ChildTransfer::Error;
    Fixture t(ChildTransfer::ChunkSize * (ChildTransfer::Window + 1));
    t.Start();
    assert(t.a->queue.size() == ChildTransfer::Window);
    t.a->queue.clear();
    t.a->status.tx_queued = Peer::MaxQueuePackets;
    assert(t.tx.Pump(t.now + 1s) && t.a->queue.empty());
    assert(t.tx.GetProgress().retries == 1 && t.tx.Transferred() == 0);
    assert(!t.tx.Pump(t.now + ChildTransfer::StallTimeout));
    assert(t.tx.GetProgress().error == Error::Stalled);
    Fixture bad(1);
    bad.Start();
    auto corrupt = bad.a->Pop();
    corrupt.payload.back() ^= 1;
    assert(!bad.rx.Receive(corrupt) && bad.rx.GetProgress().error == Error::Integrity);
    assert(!bad.rx.Transferred() && bad.rx.Data().empty());
    Fixture expired;
    assert(!expired.rx.Pump(expired.now + 30s));
    assert(expired.rx.GetProgress().error == Error::OfferTimeout);
    expired.a->Disconnect();
    assert(!expired.tx.Pump(expired.now) && expired.tx.GetProgress().error == Error::SessionLost);
}

void Faults() {
    {
        Fixture t;
        t.Start();
        auto bad = t.a->Pop();
        bad.payload[DataOffset + 28] = 0xff;
        assert(!t.rx.Receive(bad) && t.rx.Failed());
    }
    {
        Fixture t;
        t.Start();
        auto bad = t.a->Pop();
        bad.payload[DataOffset + 28] = 2; // partial final chunk with oversized body
        assert(!t.rx.Receive(bad) && t.rx.Failed());
    }
    {
        Fixture t;
        auto p = t.a->Pop();
        std::fill_n(p.payload.begin() + DataOffset + 17, 4, 0);
        assert(!t.rx.Receive(p) && t.rx.Failed() && t.rx.Data().empty());
    }
    {
        Fixture t;
        t.Start();
        assert(!t.rx.Pump(t.now + 6s) && t.rx.Failed());
    }
    {
        Fixture t;
        t.Start();
        t.b.reset();
        assert(!t.rx.Receive(t.a->Pop()) && t.rx.Failed());
    }

    {
        Fixture t;
        auto p = t.a->Pop();
        p.payload[DataOffset + 17] = 5; // > 64 MiB
        assert(!t.rx.Receive(p) && t.rx.Failed() && !t.rx.Size());
    }
    {
        Fixture t;
        t.Start();
        auto p = t.a->Pop();
        assert(t.rx.Receive(p));
        p.payload.back() ^= 1;
        assert(!t.rx.Receive(p) && t.rx.Failed() && !t.rx.Complete());
    }
    {
        Fixture t(1);
        t.Start();
        auto p = t.a->Pop();
        p.payload.back() ^= 1;
        assert(!t.rx.Receive(p) && t.rx.Failed() && t.b->queue.empty());
    }
    {
        Fixture t;
        ++t.b->status.generation;
        assert(!t.rx.Receive(t.a->Pop()) && t.rx.Failed());
    }
    {
        Fixture t;
        t.Start();
        t.a->address = C;
        assert(!t.tx.Pump(t.now) && t.tx.Failed());
    }
    {
        Fixture t;
        t.a->Pop();
        t.a->race = true;
        assert(!t.tx.Pump(t.now + 1s) && t.a->queue.empty() && t.tx.Failed());
        assert(!t.tx.Pump(t.now + 2s) && t.tx.Failed());
    }
    {
        Fixture t;
        assert(t.rx.Receive(t.a->Pop()));
        assert(!t.rx.Pump(t.now + 30s) && !t.rx.Accept());
        assert(!t.tx.Pump(t.now + 30s));
    }
    {
        Fixture t;
        t.Start();
        t.a->queue.clear();
        for (int i = 0; i < 20; ++i) {
            t.now += 250ms;
            assert(t.tx.Pump(t.now) && t.a->queue.size() == 3);
            t.a->queue.clear();
        }
        assert(!t.tx.Pump(t.now + 250ms) && t.tx.Failed());
    }
}
} // namespace

int main() {
    for (auto n : {1U, 1399U, 1400U, 1401U, 22400U, 22401U, 300001U})
        Normal(n);
    LossAndBackpressure();
    Admission();
    NearbyWire();
    Faults();
    ProgressAndRecovery();
    Cancellation();
    NoProgress();
    std::puts("PASS offline child transfer admission, bounds, loss, conflict, backpressure, progress and cancellation");
}
