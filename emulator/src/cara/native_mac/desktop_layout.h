#pragma once
#include <algorithm>
#include <cmath>
#include "common/common_types.h"
#include "core/frontend/framebuffer_layout.h"

namespace Cara::Desktop {
enum class Mode { Stacked, Side, Pip };
struct Arrangement {
    Mode mode = Mode::Stacked;
    bool swapped = false;
    bool fps = false;
    double x = .98, y = .96;
    int percent = 26;
    unsigned revision = 0;
};
// The UI and SDL event loop share the main thread. Presentation workers get a
// snapshot of the canvas choice in the swap command.
inline Arrangement screens;

struct Canvas { int x,y,w,h; };
inline Canvas Wide(int w,int h) {
    const int unit = std::min(w/16,h/9);
    return {(w-16*unit)/2,(h-9*unit)/2,16*unit,9*unit};
}
inline Layout::FramebufferLayout Pip(int w,int h,const Arrangement& a) {
    auto box = Wide(w,h);
    unsigned tw = box.h*(a.swapped ? 4 : 5)/3;
    unsigned tx = box.x+(box.w-tw)/2;
    unsigned bw = std::max(4,box.w*a.percent/400*4);
    if (a.swapped) bw = std::max(5u,bw/5*5);
    unsigned bh = a.swapped ? bw*3/5 : bw*3/4;
    unsigned bx = box.x+std::lround((box.w-int(bw))*a.x);
    unsigned by = box.y+std::lround((box.h-int(bh))*a.y);
    Layout::FramebufferLayout result{unsigned(w),unsigned(h),true,true,
            {tx,unsigned(box.y),tx+tw,unsigned(box.y+box.h)}, {bx,by,bx+bw,by+bh}};
    if (a.swapped) std::swap(result.top_screen,result.bottom_screen);
    return result;
}
inline void Move(Arrangement& a, Canvas box,int w,int h,int x,int y) {
    a.x=std::clamp(double(x-box.x)/std::max(1,box.w-w),0.,1.);
    a.y=std::clamp(double(y-box.y)/std::max(1,box.h-h),0.,1.);
    ++a.revision;
}
}
