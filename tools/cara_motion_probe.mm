// SPDX-License-Identifier: GPL-2.0-or-later
#import <Foundation/Foundation.h>
#import <MetalFX/MetalFX.h>
#include "../emulator/src/ios/cara_motion_compute.h"
#include <vector>
#include <algorithm>
#include <cstdio>
#include <cmath>
#include "cara_motion_geometry.h"
using Pixels=std::vector<uint32_t>;
constexpr int W=400,H=240,N=W*H;
struct Scene {
    Pixels pixels=Pixels(N);
    std::vector<float> depth=std::vector<float>(N);
    std::vector<_Float16> vectors=std::vector<_Float16>(N*2);
};
Scene frame(int step,int dx,int dy,bool object,bool hud=false) {
    Scene s;
    for(int y=0;y<H;y++) for(int x=0;x<W;x++) {
        int i=y*W+x;
        bool overlay=hud && x>=20&&x<128&&y>=12&&y<40;
        bool front=object&&x>=96+dx*step&&x<208+dx*step&&y>=80+dy*step&&y<160+dy*step;
        bool moving=(!object||front)&&!overlay;
        int u=x+100-(moving?step*dx:0),v=y+100-(moving?step*dy:0);
        int value=((u*17+v*23+(u*v)%53+(u/9)*29+(v/7)*41)%175)+32;
        s.pixels[i]=overlay?((x/3+y/5)%2?0xffffffff:0xff101010):
            (front?0xffe00000u+value*257u:0xff000000u+value*65793u);
        s.depth[i]=overlay?.1f:front?.6f:.95f;
        s.vectors[2*i]=moving?-2*dx:0;
        s.vectors[2*i+1]=moving?-2*dy:0;
    }
    return s;
}
double error(const Pixels& a,const Pixels& b,int x0=10,int y0=10,int x1=390,int y1=230) {
    double e=0;
    for(int y=y0;y<y1;y++)for(int x=x0;x<x1;x++)for(int c=0;c<24;c+=8)
        e+=abs(int((a[y*W+x]>>c)&255)-int((b[y*W+x]>>c)&255));
    return e/(3*(x1-x0)*(y1-y0));
}
int main(int argc,char**argv) { @autoreleasepool {
    if(argc!=2&&argc!=3)return 2;
    auto gpu=MTLCreateSystemDefaultDevice();
    if(!gpu)return 3;
    NSError* err=nil;
    auto source=[NSString stringWithContentsOfFile:@(argv[1]) encoding:NSUTF8StringEncoding error:&err];
    auto lib=[gpu newLibraryWithSource:source options:nil error:&err];
    Cara::Motion::Compute c;
    if(!lib || !c.init(gpu,lib,&err)){NSLog(@"%@",err);return 4;}
    auto q=[gpu newCommandQueue];
    auto tex=[&](MTLPixelFormat fmt,MTLTextureUsage usage,MTLStorageMode storage=MTLStorageModeShared,int height=H){
        auto d=[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:fmt width:W height:height mipmapped:NO];
        d.usage=usage; d.storageMode=storage; return [gpu newTextureWithDescriptor:d];
    };
    auto bgra=MTLPixelFormatBGRA8Unorm;
    auto a=tex(bgra,MTLTextureUsageShaderRead),b=tex(bgra,MTLTextureUsageShaderRead);
    auto read=tex(bgra,MTLTextureUsageShaderRead);
    auto put=[](id<MTLTexture> t,const void* p){[t replaceRegion:MTLRegionMake2D(0,0,W,t.height) mipmapLevel:0 withBytes:p bytesPerRow:W*4];};
    auto finish=[&](id<MTLCommandBuffer> cb,id<MTLTexture> out){
        auto blit=[cb blitCommandEncoder];
        [blit copyFromTexture:out toTexture:read];[blit endEncoding];[cb commit];[cb waitUntilCompleted];
        if(cb.status!=MTLCommandBufferStatusCompleted){NSLog(@"%@",cb.error);exit(5);}
        Pixels result(N);
        [read getBytes:result.data() bytesPerRow:W*4 fromRegion:MTLRegionMake2D(0,0,W,H) mipmapLevel:0];
        return result;
    };
    printf("GPU %s, errors in RGB levels (0–255)\n",gpu.name.UTF8String);
    int failures=0;
    for(int mode=0;mode<6;mode++) {
        int dx=mode==0?0:mode==4?-3:mode==5?1:4, dy=mode==4?2:0;
        bool object=mode==2;
        auto prev=frame(0,dx,dy,object,true),truth=frame(1,dx,dy,object,true),cur=frame(2,dx,dy,object,true);
        if(mode==3){std::fill(cur.pixels.begin(),cur.pixels.end(),0xff52dc14u);truth=cur;}
        put(a,prev.pixels.data());put(b,cur.pixels.data());
        auto cmd=[q commandBuffer]; if(!c.encode(cmd,a,b))return 6;
        auto actual=finish(cmd,c.middle);
        double hold=error(cur.pixels,truth.pixels), mae=error(actual,truth.pixels);
        double glyph=error(actual,truth.pixels,20,12,128,40);
        printf("%s hold %.3f custom %.3f HUD %.3f", (const char*[]){"static","pan","object","cut","diagonal","slow"}[mode],hold,mae,glyph);
        if(mode==2)printf(" moving interior %.3f revealed edge %.3f",error(actual,truth.pixels,112,90,196,150),error(actual,truth.pixels,96,80,104,160));
        puts("");
        if(glyph!=0 || ((mode==0||mode==3)?actual!=truth.pixels:mae>=hold))++failures;
        if(mode==1) {
            auto atlasA=tex(bgra,MTLTextureUsageShaderRead,MTLStorageModeShared,480);
            auto atlasB=tex(bgra,MTLTextureUsageShaderRead,MTLStorageModeShared,480);
            Pixels fa(N,0xff00ffff),fb(N,0xffff00ff);
            fa.insert(fa.end(),prev.pixels.begin(),prev.pixels.end());fb.insert(fb.end(),cur.pixels.begin(),cur.pixels.end());
            put(atlasA,fa.data());put(atlasB,fb.data());
            auto pair=[q commandBuffer];c.encode(pair,atlasA,atlasB);
            if(finish(pair,c.middle)!=actual)++failures;
            auto pipeline=[MTLRenderPipelineDescriptor new];
            pipeline.vertexFunction=[lib newFunctionWithName:@"triangle"];
            pipeline.fragmentFunction=[lib newFunctionWithName:@"lcd"];
            pipeline.colorAttachments[0].pixelFormat=bgra;
            auto render=[gpu newRenderPipelineStateWithDescriptor:pipeline error:&err];
            if(!render){NSLog(@"%@",err);return 9;}
            // Asymmetric lower panel catches flipped axes, leakage and padding.
            for(int j=0;j<N;j++)fb[j]=0xff000000u|unsigned(j*12347&0xffffff);
            put(atlasB,fb.data());
            for(int generated=0;generated<2;generated++) {
                auto cb=[q commandBuffer];
                auto target=tex(bgra,MTLTextureUsageRenderTarget,MTLStorageModeShared,480);
                auto pass=[MTLRenderPassDescriptor renderPassDescriptor];
                pass.colorAttachments[0].texture=target;
                pass.colorAttachments[0].loadAction=MTLLoadActionClear;
                pass.colorAttachments[0].clearColor=MTLClearColorMake(0,0,0,1);
                pass.colorAttachments[0].storeAction=MTLStoreActionStore;
                auto enc=[cb renderCommandEncoderWithDescriptor:pass];
                [enc setRenderPipelineState:render];
                Cara::Motion::drawPanel(enc,atlasB,generated?c.middle:nil,0,{0,0,400,240,0,1});
                Cara::Motion::drawPanel(enc,atlasB,generated?c.middle:nil,1,{40,240,320,240,0,1});
                [enc endEncoding];[cb commit];[cb waitUntilCompleted];
                if(cb.status!=MTLCommandBufferStatusCompleted)return 10;
                Pixels result(N*2);
                [target getBytes:result.data() bytesPerRow:W*4 fromRegion:MTLRegionMake2D(0,0,W,H*2) mipmapLevel:0];
                int errors=0;
                for(int y=0;y<H*2;y++)for(int x=0;x<W;x++) {
                    int j=(H*2-1-y)*W+x;
                    uint32_t expected=y<H?(generated?actual[j-N]:fb[j]):
                        ((x<40||x>=360)?0xff000000:fb[j]);
                    errors+=result[y*W+x]!=expected;
                }
                printf("composite %s mismatch %d of %d pixels\n",generated?"midpoint":"original",errors,N*2);
                if(errors)++failures;
            }
            std::vector<double> durations;
            for(int i=0;i<45;i++) { @autoreleasepool {
                auto cb=[q commandBuffer];c.encode(cb,atlasA,atlasB);
                [cb commit];[cb waitUntilCompleted];
                if(cb.status!=MTLCommandBufferStatusCompleted)return 7;
                if(i>=5) durations.push_back((cb.GPUEndTime-cb.GPUStartTime)*1000.);
            }}
            std::sort(durations.begin(),durations.end());
            printf("compute-only GPU ms n=40 median %.3f p95 %.3f\n",durations[19],durations[37]);
        }
    }
    if(argc==3) {
        Pixels f[3]={Pixels(N),Pixels(N),Pixels(N)};
        for(int i=0;i<3;i++) {
            char path[1024];snprintf(path,sizeof(path),"%s/scene%d.bgra",argv[2],i);
            auto file=fopen(path,"rb");
            if(!file||fread(f[i].data(),4,N,file)!=N)return 12;
            fclose(file);
        }
        put(a,f[0].data());put(b,f[2].data());
        auto cb=[q commandBuffer]; if(!c.encode(cb,a,b))return 6;
        auto generated=finish(cb,c.middle);
        auto file=fopen("generated.bgra","wb");
        if(!file||fwrite(generated.data(),4,N,file)!=N)return 13;
        fclose(file);
        double hud=error(generated,f[1],14,10,110,28);
        printf("airship hold %.3f custom %.3f HUD %.3f full LCD\n",
               error(f[2],f[1],0,0,W,H),error(generated,f[1],0,0,W,H),hud);
        if(hud!=0||error(generated,f[1],0,0,W,H)>=error(f[2],f[1],0,0,W,H))++failures;
    }
    if(@available(macOS 26.0,*)) {
        if([MTLFXFrameInterpolatorDescriptor supportsDevice:gpu]) {
            auto d=[MTLFXFrameInterpolatorDescriptor new];
            d.inputWidth=d.outputWidth=W;d.inputHeight=d.outputHeight=H;
            d.colorTextureFormat=d.outputTextureFormat=d.uiTextureFormat=bgra;
            d.depthTextureFormat=MTLPixelFormatR32Float;d.motionTextureFormat=MTLPixelFormatRG16Float;
            auto fx=[d newFrameInterpolatorWithDevice:gpu];
            if(!fx)return 8;
            auto z=tex(d.depthTextureFormat,fx.depthTextureUsage),v=tex(d.motionTextureFormat,fx.motionTextureUsage);
            auto o=tex(bgra,fx.outputTextureUsage,MTLStorageModePrivate);
            auto pa=tex(bgra,fx.colorTextureUsage),pb=tex(bgra,fx.colorTextureUsage);
            for(int object=0;object<=1;object++) {
                for(int j=0;j<6;j++) { @autoreleasepool {
                    auto prev=frame(j*2,4,0,object),cur=frame(j*2+2,4,0,object),truth=frame(j*2+1,4,0,object);
                    // Use corresponding vertices from known planar geometry.
                    // For a translating plane all points share a displacement.
                    for(int layer=0;layer<=object;layer++) {
                        const auto before=MotionGeometry::pass(2*j,object,layer);
                        const auto after=MotionGeometry::pass(2*j+2,object,layer);
                        const auto v=before.projected-after.projected;
                        for(int i=0;i<N;i++) if((cur.depth[i]<.8f)==bool(layer)) {
                            if(std::abs(float(cur.vectors[2*i])-v.x)>.001f || std::abs(v.y)>.001f)return 11;
                            cur.vectors[2*i]=v.x;cur.vectors[2*i+1]=v.y;
                        }
                    }
                    auto plane=MotionGeometry::pass(2*j+2,object,false);
                    auto card=MotionGeometry::pass(2*j+2,object,true);
                    for(auto& z:cur.depth)z=z<.8f?card.projected.z:plane.projected.z;
                    if(@available(macOS 27.0,*)) {
                        fx.worldToViewMatrix=plane.view;
                        fx.viewToClipMatrix=MotionGeometry::projection();
                    }
                    put(pa,prev.pixels.data());put(pb,cur.pixels.data());put(z,cur.depth.data());put(v,cur.vectors.data());
                    fx.prevColorTexture=pa;fx.colorTexture=pb;fx.motionTexture=v;fx.depthTexture=z;fx.outputTexture=o;
                    fx.motionVectorScaleX=fx.motionVectorScaleY=1;
                    fx.deltaTime=1.f/60;fx.nearPlane=.1;fx.farPlane=100;
                    fx.fieldOfView=60;fx.aspectRatio=float(W)/H;fx.depthReversed=NO;fx.shouldResetHistory=j==0;
                    auto cb=[q commandBuffer];[fx encodeToCommandBuffer:cb];
                    auto actual=finish(cb,o);
                    if(j==5)printf("MetalFX %s with supplied vectors/depth hold %.3f generated %.3f GPU+copy %.3f ms\n",object?"object":"pan",error(cur.pixels,truth.pixels),error(actual,truth.pixels),(cb.GPUEndTime-cb.GPUStartTime)*1000.);
                }}
            }
        }
    }
    printf("custom gate failures %d\n",failures);
    return failures?1:0;
}}
