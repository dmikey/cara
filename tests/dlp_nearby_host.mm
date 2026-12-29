// SPDX-License-Identifier: GPL-2.0-or-later
// Compiled only with the generated ARM fixture in dlp_nearby_test.py.
#import <Foundation/Foundation.h>
#include <iostream>
#include "core/hle/service/dlp/child_transfer.h"
namespace Network::Detail { void NotifyRelayWork() {} }
using namespace Service::DLP;
using namespace Service::DLP::Nearby;
using Client = Network::RelayClient;
using namespace std::chrono_literals;
static constexpr uint8_t compact[] = {
#include "synthetic-bytes.inc"
};
static_assert(sizeof(compact)==34240);
#ifndef CARA_TEST_PADDING
#define CARA_TEST_PADDING 0
#endif
// Keep the test binary small even when exercising thousands of packets.
static const Bytes fixture = [] {
    Bytes body(compact, compact + 19200);
    body.resize(body.size() + CARA_TEST_PADDING);
    body.insert(body.end(), compact + 19200, std::end(compact));
    return body;
}();
static constexpr uint64_t title=0x000400010ffac000ULL;
static Advertisement Ad() {
    Advertisement a{};
    a.title_id=title; a.chunk_size=182*1440; a.transfer_size=fixture.size()-0x3ac0;
    a.name=u"Cara Fixture"; a.description=u"Local synthetic test"; a.tiled_icon.fill(0x1bbf);
    return a;
}
static Packet wrap(Frame bytes) {
    Packet p{Cara::Relay::Kind::Data,1,{},Cara::Relay::Broadcast,{}};
    auto& b=p.payload;b={0xaa,0xaa,3,0,0,0,0x87,0x6d};
    auto put=[&](uint16_t n){b.push_back(n>>8);b.push_back(n);};
    put(14+bytes.size());put(0);put(10+bytes.size());put(1);put(0);put(0xffff);put(1);
    b.insert(b.end(),bytes.begin(),bytes.end());
    return p;
}
int main(int argc,char** argv) {
 @autoreleasepool {
    setbuf(stdout,nullptr);
    if(argc==2 && std::string(argv[1])=="--offline") {
        Scan scan;
        if(!scan.Begin(42,title))return 10;
        auto now=Clock::now(); auto q=scan.Poll(now);
        auto frames=Respond(Ad(),*q);
        if(!frames)return 11;
        for(auto& f:*frames){
            auto packet=wrap(f);packet.transmitter={2,1,2,3,4,5};
            auto b=Body(packet);if(!b)return 12;
            scan.Accept(*b,packet.transmitter,now);
        }
        auto ad=scan.Result(now);
        if(!ad || ad->title_id!=title || ad->transfer_size!=fixture.size()-0x3ac0 || ad->name!=Ad().name)return 13;
        puts("PASS offline four-frame advertisement and synthetic metadata");return 0;
    }
    Client::Config cfg;cfg.endpoint="cara-nearby://host";
    if(argc!=1 || !std::getline(std::cin,cfg.room) || cfg.room.size()!=12 ||
       cfg.room.find_first_not_of("0123456789")!=std::string::npos)return 2;
    auto session=Client::Create();
    if(!session->Connect(std::move(cfg)))return 3;
    auto generation=session->GetStatus().generation;
    auto deadline=Clock::now()+150s;
    ChildTransfer x;uint32_t epoch=0;Client::Mac peer{};
    enum Phase{Scanning,Offering,Joined,Launched,Done}phase=Scanning;
    auto send=[&](Frame bytes){
        return session->IsNearby() && session->TrySendForGeneration(wrap(bytes),generation);
    };
    auto control=[&](uint8_t op,Bytes data={}){
        auto b=Prefix(epoch);b.push_back(op);b.insert(b.end(),data.begin(),data.end());return send(b);
    };
    puts("host ready");
    bool connected=false;
    while(Clock::now()<deadline && phase!=Done) {
     @autoreleasepool {
        [[NSRunLoop mainRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.004]];
        auto status=session->GetStatus();
        if(status.generation!=generation || status.state==Client::State::Failed ||
           status.state==Client::State::Disconnected){puts("session ended");return 4;}
        if(!session->IsNearby())continue;
        if(!connected){puts("authenticated");connected=true;}
        for(auto& entry:session->Drain()) {
            auto& p=entry.packet;
            if(entry.peer_left || entry.source_id!=2)return 5;
            if(epoch && peer!=p.transmitter)continue;
            if(IsTransferPacket(p)){
                if(phase==Offering && !x.Receive(p) && x.Failed())return 6;
                continue;
            }
            auto body=Body(p);if(!body || body->size()<=8)continue;
            const auto nonce=Service::DLP::Detail::Read32(*body,4);
            if(phase==Scanning && body->size()==16){
                auto frames=Respond(Ad(),*body);if(!frames)continue;
                peer=p.transmitter;epoch=nonce;
                Bytes identity(20);identity[0]='Q';identity[2]='A';
                if(!control(Identity,identity))return 7;
                for(auto& f:*frames)if(!send(f))return 8;
                puts("advertised");continue;
            }
            if(!epoch || nonce!=epoch)continue;
            const auto op=(*body)[8]; const auto n=body->size()-9;
            if(op==RequestChild && !n && phase==Scanning) {
                if(!x.Offer(session,peer,epoch,title,fixture))return 14;
                phase=Offering;printf("offering %zu\n", fixture.size());
            } else if(op==Join && n==20 && phase==Offering && x.Complete()){
                if(!control(Admit) || !control(ReadyCheck))return 15;
                phase=Joined;puts("transfer complete, admitted, ready check");
            } else if(op==HasCopy && !n && phase==Joined) {
                Bytes pass(9);arc4random_buf(pass.data(),pass.size());
                if(!control(Launch,pass))return 16;
                phase=Launched;puts("launch control sent");
            } else if(op==Received && !n && phase==Launched){
                phase=Done;puts("PASS received");break;
            } else if(op==Leave){puts("peer left");return 17;}
        }
        if(phase==Offering && !x.Pump(Clock::now()))return 18;
     }
    }
    if(phase==Done)[[NSRunLoop mainRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.6]];
    session->Disconnect();
    return phase==Done?0:19;
 }
}
