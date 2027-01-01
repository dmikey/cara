// SPDX-License-Identifier: GPL-2.0-or-later
#include "ios/cara_motion_clock.h"
#include "ios/cara_motion_evidence.h"
#include <cassert>
#include <cstdio>
using namespace Cara::Motion;
int main() {
    for(int hz : {60,90,120}) {
        Clock c;
        int originals=0,middles=0;
        for(int i=0;i<hz*10+1;i++) {
            c.tick(1.+double(i)/hz);
            if(c.realDue) {++originals; c.presentedReal();continue;}
            if ((i*60)/hz>=600 || (i*60)/hz<=originals-1)continue;
            if(c.interpolate(1./60,originals>0,false))++middles;
            else ++originals;
        }
        printf("%d Hz, 10 seconds: %d originals, %d midpoints\n",hz,originals,middles);
        assert(originals==600);
        assert(hz==120?middles==598:middles==0);
    }
    Clock c;
    for(int i=0;i<8;i++)c.tick(1.+double(i)/120);
    assert(!c.interpolate(.016,false,false));
    assert(!c.interpolate(.016,true,true));
    assert(!c.interpolate(.05,true,false));
    assert(!c.interpolate(.001,true,false));
    assert(c.interpolate(.016,true,false));
    c.presentedReal();
    c.tick(1.2);
    assert(!c.interpolate(.016,true,false));
    Audit a;
    a.record(1,true,false,1,true,22);
    a.record(2,false,true,2,true,11);
    a.record(2,false,true,2,true,11);
    a.finish(1,3);
    a.record(1,true,false,1,true,33);
    a.record(2,false,true,2,true,11);
    a.finish(1,3);
    assert(a.counts.matches==1 && a.counts.uniformsChanged==1);
    assert(a.counts.ambiguous==2 && a.counts.directLCD==2);
    for(int i=0;i<4100;i++)a.record(4,false,false,i,false,0);
    assert(a.counts.overflow==4);
    puts("Clock, discontinuity, duplicate draw and bounded audit cases passed");
}
