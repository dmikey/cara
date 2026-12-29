// SPDX-License-Identifier: GPL-2.0-or-later
#include "network/nearby_play.h"
#include <cassert>
#include <cstdio>
using namespace Network;
using namespace Network::Detail;
int main() {
    RelayClient::Config config;
    config.endpoint = "cara-nearby://host";
    config.room = "000012345678";
    assert(ValidNearbyConfig(config));
    config.endpoint = "cara-nearby://join";
    assert(ValidNearbyConfig(config));
    config.password = "private";
    assert(!ValidNearbyConfig(config));
    config.password.clear();
    config.room = "00001234567x";
    assert(!ValidNearbyConfig(config));
    RelaySession a({2,1,2,3,4,5}), b({2,6,7,8,9,10});
    a.Begin(); b.Begin();
    assert(AdmitNearby(a,true) && AdmitNearby(b,false) && !AdmitNearby(a,false));
    RelayClient::Packet beacon{Cara::Relay::Kind::Beacon,1,{},Cara::Relay::Broadcast,Cara::Relay::Bytes(12)};
    assert(a.Send(beacon));
    const auto& frame = a.outgoing.front();
    assert(!ReceiveNearby(b,frame.data(),frame.size()));
    assert(!ReceiveNearby(b,frame.data()+5,frame.size()-6));
    assert(ReceiveNearby(b,frame.data()+5,frame.size()-5));
    auto packets=b.Drain();
    assert(packets.size()==1 && packets[0].source_id==1 && packets[0].packet.transmitter==a.local);
    assert(b.Send(beacon));
    const auto reply=b.outgoing.front();
    assert(ReceiveNearby(a,reply.data()+5,reply.size()-5));
    assert(a.Drain().front().source_id==2);
    auto generation=b.status.generation;
    b.Disconnect();
    assert(!ReceiveNearby(b,frame.data()+5,frame.size()-5));
    b.Begin();
    assert(AdmitNearby(b,false));
    assert(!b.SendForGeneration(beacon,generation));
    for (unsigned i=0;i<RelayClient::MaxQueuePackets;++i)
        assert(ReceiveNearby(b,frame.data()+5,frame.size()-5));
    assert(!ReceiveNearby(b,frame.data()+5,frame.size()-5));
    assert(b.status.failure==RelayClient::Failure::QueueLimit);
    puts("PASS nearby configuration, two-way UDS packets, malformed frames, stale generation and queue limit");
}
