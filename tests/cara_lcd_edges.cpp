// SPDX-License-Identifier: GPL-2.0-or-later
// clang++ -std=c++20 -O2 -framework OpenGL tests/cara_lcd_edges.cpp -o /tmp/lcd-edges
#define GL_SILENCE_DEPRECATION
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl3.h>
#include "../emulator/src/cara/display_scaling.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace {
using Pixel = std::uint32_t;
using Image = std::vector<Pixel>;
void require(bool ok, const char* message) {
    if (!ok) {
        std::fprintf(stderr, "LCD test failure: %s\n", message);
        std::exit(1);
    }
}
struct Target {
    GLuint fbo{}, tex{};
    Target() {
        glGenFramebuffers(1, &fbo);
        glGenTextures(1, &tex);
    }
    ~Target() {
        glDeleteTextures(1, &tex);
        glDeleteFramebuffers(1, &fbo);
    }
    void allocate(int w, int h, const Pixel* src = nullptr) {
        glBindTexture(GL_TEXTURE_2D, tex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, src);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
        require(glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE, "framebuffer");
    }
    Image read(int w, int h) const {
        Image out(w*h);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
        glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, out.data());
        return out;
    }
};

void test() {
    Target original, staged, output;
    glDisable(GL_DITHER);
    glClearColor(0,0,0,0);
    auto forbidden = [](auto...) { require(false, "unnecessary repair"); };
    for (unsigned screen : {0u,1u}) for (bool stereo : {false,true}) {
        Cara::RepairLCDEdges(stereo,screen,false,3,1501,901,forbidden);
        Cara::RepairLCDEdges(stereo,screen,true,3,0,901,forbidden);
        Cara::RepairLCDEdges(stereo,screen,true,3,1501,0,forbidden);
        Cara::RepairLCDEdges(stereo,screen,true,3,800,480,forbidden);
        Cara::RepairLCDEdges(stereo,screen,true,3,screen?960:1200,720,forbidden);
    }
    std::uint64_t pixels=0, changed=0, corners=0, seams=0, repairs=0;
    unsigned cases=0;
    for (auto [sourceScale, scale] : {std::array{1,1},{2,2},{3,3},{3,4},{4,4}}) {
        const int aw=400*scale, ah=480*scale;
        const int w=400*sourceScale, h=480*sourceScale;
        Image source(w*h);
        // R/B distinguish the two eyes, lower LCD and padding. A changing green
        // component exposes distortion of the axis that should remain filtered.
        for (int y=0;y<h;++y) for (int x=0;x<w;++x) {
            Pixel rb = y>=h/2 ? (x<w/2 ? 0x000000ffu : 0x00ff0000u) :
                (x<40*sourceScale || x>=360*sourceScale ? 0x00ff00ffu : 0);
            source[y*w+x]=0xff000000u | rb | (Pixel((x*37+y*19)%127+64)<<8);
        }
        original.allocate(w,h,source.data());
        if (sourceScale!=scale) {
            staged.allocate(aw,ah);
            glBindFramebuffer(GL_READ_FRAMEBUFFER, original.fbo);
            glBlitFramebuffer(0,0,w,h,0,0,aw,ah,GL_COLOR_BUFFER_BIT,GL_NEAREST);
        }
        const Target& atlas=sourceScale==scale ? original : staged;
        const Image data=atlas.read(aw,ah);
        for (unsigned screen : {0u,1u}) for (bool stereo : {false,true}) {
            const int sw=(screen?320:400)*scale, sh=240*scale;
            const int sx=screen?40*scale:0, sy=screen?0:sh;
            for (auto [dw,dh] : {std::array{screen?1201:1501,901},
                                 {screen?1602:2002,1203},{317,191},{sw,sh},
                                 {sw+2,sh-1},{sw-2,sh+1},{1,1},{4095,35},{33,4095}}) {
                constexpr int left=3, bottom=2;
                const int stride=dw+8, height=dh+5;
                output.allocate(stride,height);
                glClear(GL_COLOR_BUFFER_BIT);
                glBindFramebuffer(GL_READ_FRAMEBUFFER, atlas.fbo);
                glBlitFramebuffer(sx,sy,sx+sw,sy+sh,left,bottom,left+dw,bottom+dh,
                                  GL_COLOR_BUFFER_BIT,GL_LINEAR);
                const auto before=output.read(stride,height);
                glBindFramebuffer(GL_READ_FRAMEBUFFER, atlas.fbo);
                Cara::RepairLCDEdges(stereo,screen,true,scale,dw,dh,
                    [&](int x0,int y0,int x1,int y1,int u0,int v0,int u1,int v1) {
                        require(x0>=sx && x1<=sx+sw && x1>x0 && y0>=sy && y1<=sy+sh && y1>y0,
                                "source range");
                        require(u0>=0 && u1<=dw && u1>u0 && v0>=0 && v1<=dh && v1>v0,
                                "destination range");
                        ++repairs;
                        glBlitFramebuffer(x0,y0,x1,y1,left+u0,bottom+v0,left+u1,bottom+v1,
                                          GL_COLOR_BUFFER_BIT,GL_LINEAR);
                    });
                const auto after=output.read(stride,height);
                require(glGetError()==GL_NO_ERROR,"blit error");
                ++cases;
                for (int y=-bottom;y<height-bottom;++y) for (int x=-left;x<stride-left;++x) {
                    const int pos=(y+bottom)*stride+x+left;
                    if (x<0 || y<0 || x>=dw || y>=dh) {
                        require(after[pos]==0,"viewport overwrite");
                        continue;
                    }
                    ++pixels;
                    const bool split=!screen && stereo, right=2*x+1>=dw;
                    const int lo=split && right ? sw/2 : 0;
                    const int hi=split && !right ? sw/2-1 : sw-1;
                    const double tx=(x+.5)*sw/dw-.5, ty=(y+.5)*sh/dh-.5;
                    const bool crossX=tx<lo || tx>hi, crossY=ty<0 || ty>sh-1;
                    if (before[pos]!=after[pos]) {
                        require(crossX || crossY,"non-border pixel changed");
                        ++changed;
                        if (crossX && crossY) ++corners;
                        if (split && crossX && tx>=0 && tx<=sw-1) ++seams;
                    }
                    const int ix=int(std::floor(tx)), iy=int(std::floor(ty));
                    const double fx=tx-ix, fy=ty-iy;
                    for (int shift : {0,8,16,24}) {
                        auto tap=[&](int u,int v) {
                            auto p=data[(sy+std::clamp(v,0,sh-1))*aw+sx+std::clamp(u,lo,hi)];
                            return double((p>>shift)&255);
                        };
                        const auto a=tap(ix,iy)*(1-fx)+tap(ix+1,iy)*fx;
                        const auto b=tap(ix,iy+1)*(1-fx)+tap(ix+1,iy+1)*fx;
                        const int expected=int(std::lround(a*(1-fy)+b*fy));
                        const int actual=int((after[pos]>>shift)&255);
                        if (std::abs(actual-expected)>1) {
                            std::fprintf(stderr,"scale=%d->%d screen=%u stereo=%d size=%dx%d "
                                "xy=%d,%d channel=%d expected=%d actual=%d\n",sourceScale,
                                scale,screen,int(stereo),dw,dh,x,y,shift/8,expected,actual);
                            require(false,"independent clamped bilinear reference");
                        }
                    }
                }
            }
        }
    }
    require(changed && corners && seams,"adversarial atlas did not exercise all repairs");
    std::printf("%u cases, %llu pixels, %llu changed (%llu corners, %llu seams), %llu repairs\n",
                cases,pixels,changed,corners,seams,repairs);
}
}
int main() {
    CGLPixelFormatAttribute attrs[]{kCGLPFAOpenGLProfile,
        CGLPixelFormatAttribute(kCGLOGLPVersion_3_2_Core), kCGLPFAAccelerated,
        CGLPixelFormatAttribute(0)};
    CGLPixelFormatObj pf{};
    GLint count{};
    CGLContextObj context{};
    if (CGLChoosePixelFormat(attrs,&pf,&count) || !count ||
        CGLCreateContext(pf,nullptr,&context) || CGLSetCurrentContext(context)) return 1;
    test();
    CGLSetCurrentContext(nullptr);
    CGLDestroyContext(context);
    CGLDestroyPixelFormat(pf);
}
