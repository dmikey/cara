// SPDX-License-Identifier: GPL-2.0-or-later
#include "ios/figure_identity.h"
#include <cassert>
int main() {
    Cara::iOS::FigureIdentity figure{};
    uint8_t version[]{0,4,4,2,1,0,0x11,3};
    uint8_t id[]{4,1,2,3,4,5,6};
    uint8_t pages[16]{1,2,3,4,5,6,7,2};
    assert(figure.Supported(version,8));
    assert(!figure.Supported(version,7));
    version[6]=0x13;
    assert(!figure.Supported(version,8));
    assert(figure.Read(id,7,pages,16));
    assert(figure.uid[6]==6 && figure.model[4]==5);
    assert(!figure.Read(id,6,pages,16));
    assert(!figure.Read(id,7,pages,15));
    pages[7]=0;
    assert(!figure.Read(id,7,pages,16));
    pages[7]=2;
    std::fill_n(pages,7,0);
    assert(!figure.Read(id,7,pages,16));
}
