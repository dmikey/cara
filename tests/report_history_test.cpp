#include "ios/report_history.h"
#include <cassert>
#include <iostream>
using namespace Cara::Reports;
int main() {
    static_assert(sizeof(History)<4096);
    History h{};
    auto now=Clock::time_point{};
    h.start(now);
    for (int i=1;i<=3500;i++) {
        costs.builds=1;
        h.frame(i,now+=std::chrono::milliseconds(10));
    }
    int count=0;
    h.visit([&](const Sample& s){
        assert(s.second==6+count++);
        assert(s.frames==s.work.builds);
        assert(s.worst_ms==10);
    });
    assert(count==30);
    now+=std::chrono::minutes(1);
    h.start(now);
    h.frame(3501,now+=std::chrono::milliseconds(90));
    assert(h.latest==35 && h.slots[5].late==1 && h.slots[5].worst_index==3501);
    h.frame(3502,now+=std::chrono::seconds(31));
    count=0;
    h.visit([&](const Sample& s){++count;assert(s.frames==1 && s.worst_index==3502);});
    assert(count==1);
    auto begin=Clock::now();
    for (unsigned i=0;i<1000000;i++) h.frame(i,Clock::now()+now.time_since_epoch());
    std::cout<<sizeof(h)<<" bytes, "<<std::chrono::duration<double,std::nano>(Clock::now()-begin).count()/1000000
             <<" ns/iteration, final bucket "<<h.latest<<'\n';
}
