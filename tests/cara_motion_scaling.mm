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
                        unsigned upscale,bool staging,bool stereo=false) {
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
                                    upscale,staging,stereo);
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
        // Keep one eye unchanged while replacing every sample in the other.
        // Compare both direction fields and the full midpoint, including seam
        // pixels, so a hidden cross-eye match cannot pass via warp fallback.
        auto readField=[&](id<MTLTexture> field) {
            constexpr unsigned stride=512;
            auto tmp=[gpu newBufferWithLength:stride*30 options:MTLResourceStorageModeShared];
            auto cmd=[queue commandBuffer];
            auto blit=[cmd blitCommandEncoder];
            [blit copyFromTexture:field sourceSlice:0 sourceLevel:0 sourceOrigin:MTLOriginMake(0,0,0)
                       sourceSize:MTLSizeMake(50,30,1) toBuffer:tmp destinationOffset:0
              destinationBytesPerRow:stride destinationBytesPerImage:stride*30];
            [blit endEncoding];
            complete(cmd);
            const auto* bytes=static_cast<const uint64_t*>(tmp.contents);
            std::vector<uint64_t> values;
            for (unsigned y=0;y<30;++y)
                values.insert(values.end(),bytes+y*stride/8,bytes+y*stride/8+50);
            return values;
        };
        auto stereo=[&](id<MTLTexture> from,id<MTLTexture> to) {
            auto cmd=[queue commandBuffer];
            require(flow.encode(cmd,from,to,true),"stereo encode");
            complete(cmd);
        };
        stereo(prev,atlas);
        auto reference=render(0,flow.middle,w,h,1,false,true);
        auto forward=readField(flow.forward), reverse=readField(flow.reverse);
        for (unsigned keep:{0u,1u}) @autoreleasepool {
            Pixels left=a,right=b;
            for (unsigned y=0;y<h;++y) for (unsigned x=0;x<w;++x) {
                if (x/(w/2)==keep) continue;
                left[(y+h)*w+x]=pattern(x+21,y+512);
                right[(y+h)*w+x]=pattern(x+21-5*s,y+512);
            }
            stereo(texture(w,2*h,&left),texture(w,2*h,&right));
            auto changed=render(0,flow.middle,w,h,1,false,true);
            auto f=readField(flow.forward), r=readField(flow.reverse);
            for (unsigned y=0;y<30;++y) for (unsigned x=25*keep;x<25*(keep+1);++x) {
                const unsigned i=y*50+x;
                require(f[i]==forward[i] && r[i]==reverse[i],"stereo flow isolation");
            }
            unsigned moved=0, interior=0;
            for (unsigned y=0;y<h;++y) for (unsigned x=w/2*keep;x<w/2*(keep+1);++x) {
                const unsigned i=(h+1-y)*(w+8)+x+3;
                require(reference[i]==changed[i],"stereo midpoint isolation");
                if (x%(w/2)>=16*s && x%(w/2)<w/2-16*s && y>=16*s && y<h-16*s) {
                    moved+=changed[i]==mid[y*w+x];
                    ++interior;
                }
            }
            require(moved>interior*.95,"stereo pan accuracy");
        }
        // Solid opposing eyes must never create a third color, even at an
        // exact center tie in an odd-width viewport or a 3x-to-4x stage.
        auto saved=atlas;
        Pixels bars=b;
        for (unsigned y=h;y<2*h;++y) for (unsigned x=0;x<w;++x)
            bars[y*w+x]=x<w/2 ? 0xff0000ffu : 0xffff0000u;
        atlas=texture(w,2*h,&bars);
        stereo(atlas,atlas);
        for (unsigned dw:{317u,799u,800u,801u,1601u})
            for (unsigned upscale:{1u,2u,4u}) for (bool generated:{false,true}) @autoreleasepool {
                auto out=render(0,generated?flow.middle:nil,dw,173,upscale,true,true);
                for (unsigned y=0;y<173;++y) for (unsigned x=0;x<dw;++x)
                    require(out[(y+2)*(dw+8)+x+3]==(2*x+1<dw?0xff0000ffu:0xffff0000u),
                            "stereo seam");
            }
        require(render(1,nil,317,191,4,true,false)==render(1,flow.middle,317,191,4,true,true),
                "bottom never split");
        atlas=saved;
        std::printf("%ux stereo eye isolation, pan and seam checks passed\n",s);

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
