// SPDX-License-Identifier: GPL-2.0-or-later
#include <cassert>
#include <iostream>
#include "core/hle/service/dlp/nearby_session.h"

int main() {
    using namespace Service::DLP;
    using namespace std::chrono_literals;
    const Cara::Relay::Mac peer{2,1,1,1,1,1}, other{2,2,2,2,2,2};
    const auto now = Nearby::Clock::time_point{} + 1s;
    Advertisement ad{};
    ad.title_id = 0x0004000100001120;
    ad.chunk_size = 1440;
    ad.transfer_size = 108800;
    ad.name = u"Local test";
    Nearby::Scan scan;
    assert(!scan.Begin(0,ad.title_id));
    assert(!scan.Begin(7,0));
    assert(scan.Begin(7,ad.title_id));
    assert(!scan.Begin(9,ad.title_id));
    auto request = scan.Poll(now);
    assert(request && !scan.Poll(now+100ms));
    assert(!Nearby::Respond(ad,Nearby::Query(7,ad.title_id+16)));
    auto packets = Nearby::Respond(ad,*request);
    assert(packets);
    for (int i=0;i<3;++i) {
        assert(!scan.Accept((*packets)[i],peer,now));
        assert(!scan.Accept((*packets)[i],peer,now));
    }
    assert(!scan.Result(now));
    assert(!scan.Accept((*packets)[3],other,now));
    assert(scan.Accept((*packets)[3],peer,now));
    assert(scan.Result(now)->transfer_size==ad.transfer_size);
    assert(!scan.Result(now+3s));
    scan.End();
    assert(!scan.Result(now) && scan.Begin(9,ad.title_id));
    for (const auto& part:*packets) assert(!scan.Accept(part,peer,now));
    request=scan.Poll(now);
    packets=Nearby::Respond(ad,*request);
    auto& last = (*packets)[3];
    // Exercise the last icon byte, the guest checksum, and the outer trailer.
    for (size_t offset : std::array<size_t, 3>{last.size()-5, Nearby::PrefixSize+8, last.size()-1}) {
        last[offset] ^= 1;
        for (const auto& part:*packets) assert(!scan.Accept(part,peer,now));
        assert(!scan.Result(now));
        last[offset] ^= 1;
    }
    assert(scan.Accept(last, peer, now));
    scan.End();
    assert(scan.Begin(10,ad.title_id));
    request=scan.Poll(now);
    packets=Nearby::Respond(ad,*request);
    (*packets)[3].back()^=1;
    for (const auto& part:*packets) assert(!scan.Accept(part,peer,now));
    assert(!scan.Result(now));
    scan.End();
    assert(!scan.BeginAny(0));
    assert(scan.BeginAny(11));
    assert(!scan.BeginAny(12));
    request = scan.Poll(now);
    assert(request && *request == Nearby::Query(11, 0));
    packets = Nearby::Respond(ad, *request);
    assert(packets);
    for (const auto& part : *packets) scan.Accept(part, peer, now);
    assert(scan.Result(now) && scan.Result(now)->title_id == ad.title_id);
    scan.Forget();
    assert(!scan.Result(now) && scan.Active());
    scan.End();
    assert(scan.Begin(11, ad.title_id + 16));
    for (const auto& part : *packets) assert(!scan.Accept(part, peer, now));
    assert(!scan.Result(now));
    std::cout<<"PASS local scan lifecycle, stale and mixed peers, corrupted and expired metadata\n";
}
