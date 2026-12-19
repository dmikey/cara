#include <cassert>
#include "cara/native_mac/desktop_layout.h"
#include "cara/native_mac/touch_command.h"

int main() {
    using namespace Cara::Desktop;
    for (auto [w,h] : {std::pair{800,960}, {1920,1080}, {1511,907}, {3840,2160}}) {
        const auto canvas = Wide(w,h);
        assert(canvas.w*9 == canvas.h*16);
        for (bool swap : {false,true}) for (int percent : {20,26,34}) {
            Arrangement layout;
            layout.mode = Mode::Pip;
            layout.swapped = swap;
            layout.percent = percent;
            for (int edge : {-1,1}) {
                const auto initial=Pip(w,h,layout);
                const auto inset=swap ? initial.top_screen : initial.bottom_screen;
                Move(layout,canvas,inset.GetWidth(),inset.GetHeight(),edge*2*w,edge*2*h);
                const auto frame=Pip(w,h,layout);
                const auto moved=swap ? frame.top_screen : frame.bottom_screen;
                if (edge < 0) {
                    assert(moved.left==unsigned(canvas.x) && moved.top==unsigned(canvas.y));
                } else {
                    assert(moved.right==unsigned(canvas.x+canvas.w));
                    assert(moved.bottom==unsigned(canvas.y+canvas.h));
                }
                const auto& b=frame.bottom_screen;
                const auto& t=frame.top_screen;
                assert(b.GetWidth()*3==b.GetHeight()*4);
                assert(t.GetWidth()*3==t.GetHeight()*5);
                for (unsigned x : {0u,319u}) for (unsigned y : {0u,239u}) {
                    auto point=NativeMac::TouchFramebufferPoint({x,y,1},b.left,b.top,b.right,b.bottom,true);
                    assert(point && point->first>=b.left && point->first<b.right);
                    assert(point->second>=b.top && point->second<b.bottom);
                    if (b.GetWidth()>=320) {
                        assert((point->first-b.left)*320/b.GetWidth()==x);
                        assert((point->second-b.top)*240/b.GetHeight()==y);
                    }
                }
            }
        }
    }
}
