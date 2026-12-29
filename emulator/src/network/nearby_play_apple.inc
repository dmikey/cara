// SPDX-License-Identifier: GPL-2.0-or-later
// Included in relay_client_apple.mm to share the bounded queues and generation guard.
#import <MultipeerConnectivity/MultipeerConnectivity.h>
#import <CommonCrypto/CommonHMAC.h>
#include "network/nearby_play.h"
#include <atomic>

static NSString* const PlayService = @"cara-play-v1";
static NSData* PlayProof(NSString* code, NSString* host, NSString* joiner, BOOL hostProof) {
    NSString* transcript = [NSString stringWithFormat:@"cara-play-v1/%d/%@/%@",hostProof,host,joiner];
    NSData* bytes = [transcript dataUsingEncoding:NSUTF8StringEncoding];
    unsigned char digest[32];
    CCHmac(kCCHmacAlgSHA256, code.UTF8String, 12, bytes.bytes, bytes.length, digest);
    return [NSData dataWithBytes:digest length:sizeof digest];
}

@interface CaraLocalPlay : NSObject <CaraPlayControl, MCSessionDelegate, MCNearbyServiceBrowserDelegate, MCNearbyServiceAdvertiserDelegate> {
@public
    std::weak_ptr<Network::Detail::AppleState> owner;
    uint64_t generation;
    BOOL hosting;
    NSString* code;
}
- (void)start;
- (void)stop;
- (void)pump;
@end

@implementation CaraLocalPlay {
    MCSession* link;
    MCNearbyServiceBrowser* browser;
    MCNearbyServiceAdvertiser* advertiser;
    MCPeerID* remote;
    BOOL verified;
    BOOL challenged;
    std::atomic<unsigned> pendingFrames;
}
- (void)fail:(Network::RelayClient::Failure)reason {
    if (auto state = owner.lock()) Network::Detail::Fail(state,generation,reason);
}
- (void)start {
    auto state = owner.lock();
    if (!state) return;
    {
        std::lock_guard lock(state->mutex);
        if (state->nearby != self) return;
    }
    pendingFrames.store(0);
    MCPeerID* me = [[MCPeerID alloc] initWithDisplayName:NSUUID.UUID.UUIDString];
    link = [[MCSession alloc] initWithPeer:me securityIdentity:nil encryptionPreference:MCEncryptionRequired];
    link.delegate = self;
    if (hosting) {
        advertiser = [[MCNearbyServiceAdvertiser alloc] initWithPeer:me
            discoveryInfo:@{@"room":[code substringToIndex:4]} serviceType:PlayService];
        advertiser.delegate = self;
        [advertiser startAdvertisingPeer];
    } else {
        browser = [[MCNearbyServiceBrowser alloc] initWithPeer:me serviceType:PlayService];
        browser.delegate = self;
        [browser startBrowsingForPeers];
    }
    __weak CaraLocalPlay* weak = self;
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW,90*NSEC_PER_SEC),dispatch_get_main_queue(),^{
        CaraLocalPlay* strong = weak;
        if (strong && !strong->verified) [strong fail:Network::RelayClient::Failure::TLSOrNetwork];
    });
}
- (void)stop {
    browser.delegate = nil;
    advertiser.delegate = nil;
    link.delegate = nil;
    [browser stopBrowsingForPeers];
    [advertiser stopAdvertisingPeer];
    [link disconnect];
    browser = nil; advertiser = nil; link = nil; remote = nil; code = nil;
}
- (void)browser:(MCNearbyServiceBrowser*)b foundPeer:(MCPeerID*)peer withDiscoveryInfo:(NSDictionary*)info {
    dispatch_async(dispatch_get_main_queue(), ^{
        if (b != self->browser || self->remote || ![info[@"room"] isEqual:[self->code substringToIndex:4]] ||
            ![[NSUUID alloc] initWithUUIDString:peer.displayName]) return;
        self->remote = peer;
        [b invitePeer:peer toSession:self->link withContext:nil timeout:20];
        [b stopBrowsingForPeers];
    });
}
- (void)browser:(MCNearbyServiceBrowser*)b lostPeer:(MCPeerID*)peer {}
- (void)advertiser:(MCNearbyServiceAdvertiser*)a didReceiveInvitationFromPeer:(MCPeerID*)peer
       withContext:(NSData*)context invitationHandler:(void(^)(BOOL, MCSession*))accept {
    dispatch_async(dispatch_get_main_queue(), ^{
        BOOL ok = a == self->advertiser && !self->remote && context.length == 0 &&
                  [[NSUUID alloc] initWithUUIDString:peer.displayName] != nil;
        if (ok) { self->remote = peer; [a stopAdvertisingPeer]; }
        accept(ok, ok ? self->link : nil);
    });
}
- (void)browser:(MCNearbyServiceBrowser*)b didNotStartBrowsingForPeers:(NSError*)error {
    [self fail:Network::RelayClient::Failure::TLSOrNetwork];
}
- (void)advertiser:(MCNearbyServiceAdvertiser*)a didNotStartAdvertisingPeer:(NSError*)error {
    [self fail:Network::RelayClient::Failure::TLSOrNetwork];
}
- (void)session:(MCSession*)s peer:(MCPeerID*)peer didChangeState:(MCSessionState)status {
    dispatch_async(dispatch_get_main_queue(), ^{
        if (s != self->link || ![peer isEqual:self->remote]) return;
        if (status == MCSessionStateNotConnected) {
            [self fail:Network::RelayClient::Failure::TLSOrNetwork];
        } else if (status == MCSessionStateConnected && !self->challenged) {
            self->challenged = YES;
            NSString* local = s.myPeerID.displayName;
            NSData* proof = PlayProof(self->code,self->hosting ? local : peer.displayName,
                                      self->hosting ? peer.displayName : local,self->hosting);
            if (![s sendData:proof toPeers:@[peer] withMode:MCSessionSendDataReliable error:nil])
                [self fail:Network::RelayClient::Failure::TLSOrNetwork];
        }
    });
}
- (void)session:(MCSession*)s didReceiveData:(NSData*)data fromPeer:(MCPeerID*)peer {
    if (data.length > Cara::Relay::MaxOpaque) { [self fail:Network::RelayClient::Failure::ProtocolError]; return; }
    if (pendingFrames.fetch_add(1) >= Network::RelayClient::MaxQueuePackets) {
        --pendingFrames;
        [self fail:Network::RelayClient::Failure::QueueLimit];
        return;
    }
    dispatch_async(dispatch_get_main_queue(), ^{
        --self->pendingFrames;
        auto state = self->owner.lock();
        if (!state || s != self->link || ![peer isEqual:self->remote]) return;
        BOOL ok = NO;
        if (!self->verified) {
            NSString* local = s.myPeerID.displayName;
            NSData* proof = PlayProof(self->code,self->hosting ? local : peer.displayName,
                                      self->hosting ? peer.displayName : local,!self->hosting);
            if (!self->challenged || ![proof isEqualToData:data]) {
                [self fail:Network::RelayClient::Failure::AuthenticationRejected]; return;
            }
            self->code = nil;
            std::lock_guard lock(state->mutex);
            if (state->nearby != self) return;
            ok = self->verified = Network::Detail::AdmitNearby(state->wire,self->hosting);
        } else {
            std::lock_guard lock(state->mutex);
            if (state->nearby != self) return;
            ok = Network::Detail::ReceiveNearby(state->wire,static_cast<const uint8_t*>(data.bytes),data.length);
        }
        Network::Detail::NotifyRelayWork();
        if (!ok) {
            [self fail:Network::RelayClient::Failure::ProtocolError];
            Network::Detail::Stop(state,self->generation);
        }
    });
}
- (void)pump {
    auto state = owner.lock();
    if (!state) return;
    for (;;) {
        NSData* data;
        {
            std::lock_guard lock(state->mutex);
            if (state->nearby != self) return;
            auto& wire = state->wire;
            if (wire.outgoing.empty()) { state->sending = false; return; }
            const auto& frame = wire.outgoing.front();
            // Strip the internal relay header. Only the bounded Wi-Fi envelope goes on air.
            data = [NSData dataWithBytes:frame.data()+5 length:frame.size()-5];
            wire.tx_bytes -= frame.size();
            wire.outgoing.pop_front();
            wire.status.tx_queued = wire.outgoing.size();
        }
        if (![link sendData:data toPeers:@[remote] withMode:MCSessionSendDataReliable error:nil]) {
            [self fail:Network::RelayClient::Failure::TLSOrNetwork]; return;
        }
        std::lock_guard lock(state->mutex);
        if (state->nearby != self) return;
        ++state->wire.status.sent;
    }
}
- (void)session:(MCSession*)s didReceiveStream:(NSInputStream*)stream withName:(NSString*)name fromPeer:(MCPeerID*)peer { [stream close]; }
- (void)session:(MCSession*)s didStartReceivingResourceWithName:(NSString*)name fromPeer:(MCPeerID*)peer withProgress:(NSProgress*)progress { [progress cancel]; }
- (void)session:(MCSession*)s didFinishReceivingResourceWithName:(NSString*)name fromPeer:(MCPeerID*)peer atURL:(NSURL*)url withError:(NSError*)error {}
@end
