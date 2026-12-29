// SPDX-License-Identifier: GPL-2.0-or-later
#include <cassert>
#include "cara/native_mac/stylus.h"

int main() {
    Cara::Stylus p;
    p.Update(1,1,true,1);
    assert(p.visible && !p.down && p.x==160 && p.y==120);
    p.Update(.08,0,false,.016);
    p.Update(1,0,true,1);
    assert(p.down && p.x==174 && p.y==120);
    p.Update(0,1,true,.05);
    assert(p.y==134);
    p.Suspend();
    assert(!p.down && !p.visible);
    p.Update(1,0,true,.016);
    assert(!p.down && p.x==174);
    p.Update(0,0,false,.016);
    for (int i=0;i<60;++i) p.Update(-1,1,true,.05);
    assert(p.down && p.x==0 && p.y==239);
    for (int i=0;i<60;++i) p.Update(1,-1,false,.05);
    assert(!p.down && p.x==319 && p.y==0);
    Cara::StylusMask mask;
    int pad=1, other=2;
    assert(!mask.Reserved(&pad,0,false));
    mask.horizontal=2;mask.vertical=3;mask.click=9;mask.device=&pad;
    assert(mask.Reserved(&pad,9,true) && !mask.Reserved(&pad,9,false));
    assert(mask.Reserved(&pad,2,false) && mask.Reserved(&pad,3,false));
    assert(!mask.Reserved(&other,3,false) && !mask.Reserved(&pad,0,false));
    mask.device=nullptr;
    assert(!mask.Reserved(&pad,9,true));
}
