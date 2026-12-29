// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <array>
#include <algorithm>
#include <cstdint>

namespace Cara::iOS {
struct FigureIdentity {
    std::array<uint8_t,7> uid{}, model{};
    static bool Supported(const uint8_t* version, size_t length) {
        constexpr uint8_t ntag215[]{0,4,4,2,1,0,0x11,3};
        return length==8 && std::equal(ntag215,ntag215+8,version);
    }
    bool Read(const uint8_t* id, size_t length,const uint8_t* pages, size_t size) {
        // Pages 21–24. Model occupies the first seven bytes, followed by 0x02.
        if (length!=7 || id[0]!=4 || size!=16 || pages[7]!=2 ||
            std::all_of(pages,pages+7,[](uint8_t b){return b==0;}) ||
            std::all_of(pages,pages+7,[](uint8_t b){return b==255;})) return false;
        std::copy_n(id,7,uid.begin());
        std::copy_n(pages,7,model.begin());
        return true;
    }
};
}
