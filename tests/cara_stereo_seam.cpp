// SPDX-License-Identifier: GPL-2.0-or-later
// macOS host check: clang++ -std=c++20 -framework OpenGL tests/cara_stereo_seam.cpp
#define GL_SILENCE_DEPRECATION
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl3.h>
#include "../emulator/src/cara/display_scaling.h"
#include <cassert>
#include <cstdio>
#include <vector>

int main() {
    CGLPixelFormatAttribute attrs[]{kCGLPFAOpenGLProfile,
        CGLPixelFormatAttribute(kCGLOGLPVersion_3_2_Core), kCGLPFAAccelerated,
        CGLPixelFormatAttribute(0)};
    CGLPixelFormatObj pf{};
    GLint count{};
    CGLContextObj context{};
    if (CGLChoosePixelFormat(attrs, &pf, &count) || !count ||
        CGLCreateContext(pf, nullptr, &context) || CGLSetCurrentContext(context)) return 1;
    GLuint fb[2], tex[2];
    glGenFramebuffers(2, fb);
    glGenTextures(2, tex);
    unsigned changes=0, tested=0;
    for (int sw : {400,800,1200,1600}) {
        constexpr int sh=16, dh=11;
        std::vector<unsigned> source(sw*sh);
        for (int y=0;y<sh;++y)
            for (int x=0;x<sw;++x)
                source[y*sw+x]=0xff000000u | (unsigned(y*16)<<8) |
                               (x<sw/2 ? 0x000000ffu : 0x00ff0000u);
        auto storage=[&](int i,int w,int h,const void* data) {
            glBindTexture(GL_TEXTURE_2D,tex[i]);
            glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,data);
            glBindFramebuffer(GL_FRAMEBUFFER,fb[i]);
            glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,tex[i],0);
            assert(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE);
        };
        storage(0,sw,sh,source.data());
        for (int dw : {1,2,317,400,799,800,801,1280,1601,1920,2732,4095,4096}) {
            storage(1,dw+8,dh+4,nullptr);
            glClearColor(0,0,0,0);
            glClear(GL_COLOR_BUFFER_BIT);
            glBindFramebuffer(GL_READ_FRAMEBUFFER,fb[0]);
            glBlitFramebuffer(0,0,sw,sh,3,2,3+dw,2+dh,GL_COLOR_BUFFER_BIT,GL_LINEAR);
            auto read=[&] {
                glBindFramebuffer(GL_READ_FRAMEBUFFER,fb[1]);
                std::vector<unsigned> p((dw+8)*(dh+4));
                glReadPixels(0,0,dw+8,dh+4,GL_RGBA,GL_UNSIGNED_BYTE,p.data());
                glBindFramebuffer(GL_READ_FRAMEBUFFER,fb[0]);
                return p;
            };
            const auto before=read();
            auto forbidden=[](int,int) { assert(false); };
            Cara::RepairStereoSeam(false,0,true,sw,dw,forbidden);
            Cara::RepairStereoSeam(true,1,true,sw,dw,forbidden);
            Cara::RepairStereoSeam(true,0,false,sw,dw,forbidden);
            assert(before==read());
            Cara::RepairStereoSeam(true,0,true,sw,dw,[&](int sx,int dx) {
                glBlitFramebuffer(sx,0,sx+1,sh,3+dx,2,4+dx,dh+2,GL_COLOR_BUFFER_BIT,GL_LINEAR);
            });
            const auto after=read();
            for (int y=0;y<dh+4;++y) for (int x=0;x<dw+8;++x) {
                const int i=y*(dw+8)+x;
                if (x<3 || x>=dw+3 || y<2 || y>=dh+2) {
                    assert(before[i]==0 && after[i]==0);
                    continue;
                }
                const unsigned eye=(x-3)<dw/2 ? 0x000000ffu : 0x00ff0000u;
                assert((after[i]&0x00ff00ffu)==eye);
                assert((after[i]&0xff00ff00u)==(before[i]&0xff00ff00u));
                changes+=before[i]!=after[i];
                ++tested;
            }
            assert(glGetError()==GL_NO_ERROR);
        }
    }
    assert(changes>0);
    std::printf("%u output pixels verified, %u contaminated pixels corrected\n",tested,changes);
    glDeleteTextures(2,tex);
    glDeleteFramebuffers(2,fb);
    CGLSetCurrentContext(nullptr);
    CGLDestroyContext(context);
    CGLDestroyPixelFormat(pf);
}
