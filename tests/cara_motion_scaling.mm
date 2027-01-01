// SPDX-License-Identifier: GPL-2.0-or-later
// Run from the repository root. Compile with -O2 -fobjc-arc -std=c++20
// and link Metal and Foundation. Uses only generated input textures.
#import <Foundation/Foundation.h>
#include "../emulator/src/ios/cara_motion_compute.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

static void require(bool good,const char* what) {
    if (!good) { std::fprintf(stderr,"Failed %s\n",what); std::exit(1); }
}
using Pixels=std::vector<uint32_t>;
static uint32_t pattern(unsigned x,unsigned y) {
    uint32_t v=x*0x9e3779b1u+y*0xd7f6813bu;
    v^=v>>16; v*=0x7feb352du; v^=v>>15;
    return 0xff000000u|(v&0xffffffu);
}
static void complete(id<MTLCommandBuffer> cmd) {
    [cmd commit]; [cmd waitUntilCompleted];
    if (cmd.error) NSLog(@"%@",cmd.error);
    require(cmd.status==MTLCommandBufferStatusCompleted,"Metal command");
}
int main(int argc,char** argv) {
 @autoreleasepool {
    auto gpu=MTLCreateSystemDefaultDevice();
    require(gpu!=nil,"Metal device");
    auto queue=[gpu newCommandQueue];
    NSError* err=nil;
    NSString* path=argc>1?[NSString stringWithUTF8String:argv[1]]:@"emulator/src/ios/cara_motion.metal";
    NSString* src=[NSString stringWithContentsOfFile:path encoding:NSUTF8StringEncoding error:&err];
    require(src!=nil,"read shader");
    auto lib=[gpu newLibraryWithSource:src options:nil error:&err];
    if (!lib) NSLog(@"%@",err);
    require(lib!=nil,"compile shader");
    auto desc=[MTLRenderPipelineDescriptor new];
    desc.vertexFunction=[lib newFunctionWithName:@"triangle"];
    desc.fragmentFunction=[lib newFunctionWithName:@"lcd"];
    desc.colorAttachments[0].pixelFormat=MTLPixelFormatBGRA8Unorm;
    auto pipeline=[gpu newRenderPipelineStateWithDescriptor:desc error:&err];
    if (!pipeline) NSLog(@"%@",err);
    require(pipeline!=nil,"LCD pipeline");
    auto texture=[&](unsigned w,unsigned h, const Pixels* pixels) {
        auto d=[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm
                          width:w height:h mipmapped:NO];
        d.storageMode=MTLStorageModeShared;
        d.usage=pixels?MTLTextureUsageShaderRead:MTLTextureUsageRenderTarget;
        auto t=[gpu newTextureWithDescriptor:d];
        require(t!=nil,"texture");
        if (pixels) [t replaceRegion:MTLRegionMake2D(0,0,w,h) mipmapLevel:0
                           withBytes:pixels->data() bytesPerRow:w*4];
        return t;
    };
    for (unsigned s=1;s<=4;++s) @autoreleasepool {
        const unsigned w=400*s,h=240*s;
        Pixels a(w*h*2), b(a.size()), mid(w*h);
        for (unsigned y=0;y<h;++y) for (unsigned x=0;x<w;++x) {
            unsigned idx=y*w+x;
            a[idx]=pattern(x,y+9001);
            b[idx]=(x<40*s||x>=360*s)?0xffff00ffu:pattern(x,y+6001);
            a[idx+w*h]=pattern(x,y);
            b[idx+w*h]=pattern(x+4*s,y);
            mid[idx]=pattern(x+2*s,y);
        }
        auto prev=texture(w,2*h,&a),atlas=texture(w,2*h,&b),synthetic=texture(w,h,&mid);
        Cara::Motion::Compute flow;
        require(flow.init(gpu,lib,&err,s),"compute pipelines");
        auto render=[&](unsigned lcd,id<MTLTexture> middle,unsigned dw,unsigned dh,
                        unsigned upscale,bool staging) {
            const unsigned stride=dw+8;
            auto t=texture(stride,dh+6,nullptr);
            auto pass=[MTLRenderPassDescriptor renderPassDescriptor];
            auto color=pass.colorAttachments[0];
            color.texture=t; color.storeAction=MTLStoreActionStore; color.loadAction=MTLLoadActionClear;
            color.clearColor=MTLClearColorMake(0,0,0,0);
            auto cmd=[queue commandBuffer];
            auto e=[cmd renderCommandEncoderWithDescriptor:pass];
            [e setRenderPipelineState:pipeline];
            Cara::Motion::drawPanel(e,atlas,middle,lcd,MTLViewport{3,2,double(dw),double(dh),0,1},
                                    upscale,staging);
            [e endEncoding];
            complete(cmd);
            Pixels out(stride*(dh+6));
            [t getBytes:out.data() bytesPerRow:4*stride
                fromRegion:MTLRegionMake2D(0,0,stride,dh+6) mipmapLevel:0];
            require(out[2*stride+2]==0 && out[(2+dh)*stride+3]==0,"viewport clipping");
            return out;
        };
        uint64_t checked=0;
        for (unsigned lcd:{0u,1u}) for (bool generated:{false,true})
        for (unsigned upscale:{1u,2u,4u}) for (unsigned mode:{0u,1u,2u,3u}) @autoreleasepool {
            const unsigned nx=lcd?320:400,ny=240;
            const unsigned dw=(mode==0||mode==3)?nx*s:mode==1?nx*2+7:317;
            const unsigned dh=(mode==0||mode==3)?ny*s:mode==1?ny*2+3:191;
            // A fractional sibling triggers shared staging even with this LCD integral.
            const bool staged=mode!=0;
            const unsigned k=staged?std::max(s,upscale):s;
            const bool linear=upscale>1 && !(dw==nx*k && dh==ny*k);
            const auto out=render(lcd,generated?synthetic:nil,dw,dh,upscale,staged);
            auto tap=[&](int x,int y) {
                x=std::clamp(x,0,int(nx*k-1)); y=std::clamp(y,0,int(ny*k-1));
                unsigned xx=(2*x+1)*s/(2*k),yy=(2*y+1)*s/(2*k);
                if (lcd) return b[yy*w+xx+40*s];
                return generated?mid[yy*w+xx]:b[(yy+h)*w+xx];
            };
            for (unsigned y=0;y<dh;++y) for (unsigned x=0;x<dw;++x) {
                uint32_t actual=out[(dh+1-y)*(dw+8)+x+3];
                if (!linear) {
                    require(actual==tap((2*x+1)*nx*k/(2*dw),(2*y+1)*ny*k/(2*dh)),"nearest");
                } else {
                    double tx=(x+.5)*nx*k/dw-.5,ty=(y+.5)*ny*k/dh-.5;
                    int i=int(std::floor(tx)),j=int(std::floor(ty));
                    double fx=tx-i,fy=ty-j;
                    for (unsigned shift:{0u,8u,16u,24u}) {
                        auto lane=[&](int u,int v){return double((tap(u,v)>>shift)&255);};
                        double lo=(1-fx)*lane(i,j)+fx*lane(i+1,j);
                        double hi=(1-fx)*lane(i,j+1)+fx*lane(i+1,j+1);
                        require(std::abs(int((actual>>shift)&255)-std::lround((1-fy)*lo+fy*hi))<=1,
                                "staged linear");
                    }
                }
                ++checked;
            }
        }
        std::vector<double> ms;
        for (unsigned i=0;i<9;++i) @autoreleasepool {
            auto cmd=[queue commandBuffer];
            require(flow.encode(cmd,prev,atlas),"pan encode");
            complete(cmd);
            if (i>=2) ms.push_back((cmd.GPUEndTime-cmd.GPUStartTime)*1000);
        }
        auto pan=render(0,flow.middle,w,h,1,false);
        unsigned correct=0,count=0;
        for (unsigned y=16*s;y<h-16*s;++y) for (unsigned x=16*s;x<w-16*s;++x) {
            ++count;
            correct+=pan[(h+1-y)*(w+8)+x+3]==mid[y*w+x];
        }
        std::sort(ms.begin(),ms.end());
        std::printf("%ux checked=%llu pan_inside_exact=%.4f GPU_ms_median=%.3f min=%.3f max=%.3f\n",
                    s,(unsigned long long)checked,double(correct)/count,ms[3],ms.front(),ms.back());
        std::fflush(stdout);
        require(correct>count*.95,"pan interior accuracy");
    }
 }
}
