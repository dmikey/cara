// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#import <Metal/Metal.h>
namespace Cara::Motion {
struct Compute {
    id<MTLComputePipelineState> search = nil, warp = nil;
    id<MTLTexture> forward = nil, reverse = nil, middle = nil;
    bool init(id<MTLDevice> gpu, id<MTLLibrary> lib, NSError** error, unsigned scale=1) {
        if (scale<1 || scale>4) return false;
        auto pipeline = [&](NSString* name) {
            id<MTLFunction> f = [lib newFunctionWithName:name];
            return f ? [gpu newComputePipelineStateWithFunction:f error:error] : nil;
        };
        search = pipeline(@"estimate");
        if (!search) return false;
        warp = pipeline(@"midpoint");
        auto texture = [&](NSUInteger w, NSUInteger h, MTLPixelFormat fmt) {
            auto d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:fmt width:w height:h mipmapped:NO];
            d.storageMode = MTLStorageModePrivate;
            d.usage = MTLTextureUsageShaderRead | MTLTextureUsageShaderWrite;
            return [gpu newTextureWithDescriptor:d];
        };
        forward = texture(50,30,MTLPixelFormatRGBA16Float);
        reverse = texture(50,30,MTLPixelFormatRGBA16Float);
        middle = texture(400*scale,240*scale,MTLPixelFormatBGRA8Unorm);
        return warp && forward && reverse && middle;
    }
    bool encode(id<MTLCommandBuffer> cmd, id<MTLTexture> a, id<MTLTexture> b, bool stereo=false) {
        if (!cmd || !middle || a.width!=middle.width || (a.height!=middle.height && a.height!=2*middle.height) ||
            a.width!=b.width || a.height!=b.height) return false;
        auto e = [cmd computeCommandEncoder];
        if (!e) return false;
        const uint32_t eyeWidth=stereo ? 200u : 400u;
        [e setBytes:&eyeWidth length:sizeof(eyeWidth) atIndex:0];
        [e setComputePipelineState:search];
        for (int i=0;i<2;i++) {
            [e setTexture:i?b:a atIndex:0];
            [e setTexture:i?a:b atIndex:1];
            [e setTexture:i?reverse:forward atIndex:2];
            [e dispatchThreads:MTLSizeMake(50,30,1) threadsPerThreadgroup:MTLSizeMake(8,8,1)];
        }
        [e memoryBarrierWithScope:MTLBarrierScopeTextures];
        [e setComputePipelineState:warp];
        [e setTexture:a atIndex:0]; [e setTexture:b atIndex:1];
        [e setTexture:forward atIndex:2]; [e setTexture:reverse atIndex:3];
        [e setTexture:middle atIndex:4];
        [e dispatchThreads:MTLSizeMake(middle.width,middle.height,1) threadsPerThreadgroup:MTLSizeMake(8,8,1)];
        [e endEncoding];
        return true;
    }
};
}

namespace Cara::Motion {
// UV origin is lower-left. Only the upper LCD can use the generated image.
inline void drawPanel(id<MTLRenderCommandEncoder> encoder, id<MTLTexture> atlas,
                      id<MTLTexture> middle, unsigned screen, MTLViewport bounds,
                      unsigned upscale=1, bool needsStaging=true, bool stereo=false) {
    if (!atlas || screen>1 || bounds.width<1 || bounds.height<1) return;
    const bool mid=screen==0 && middle!=nil;
    const unsigned scale=unsigned(atlas.width/400);
    if (scale<1 || scale>4 || atlas.width!=400*scale || atlas.height!=480*scale ||
        (mid && (middle.width!=atlas.width || middle.height!=240*scale))) return;
    const unsigned stage=needsStaging && upscale>scale ? upscale : scale;
    const unsigned w=screen?320:400, h=240;
    const unsigned dw=unsigned(bounds.width), dh=unsigned(bounds.height);
    const bool integral=dw>=w*stage && dh>=h*stage && dw%(w*stage)==0 &&
                        dh%(h*stage)==0 && dw/(w*stage)==dh/(h*stage);
    const uint32_t panel[][4]={
        {screen?40u*scale:0u,screen||mid?0u:240u*scale,w*stage,h*stage},
        {scale,stage,unsigned(upscale>1 && !integral),unsigned(!screen && stereo)},
        {uint32_t(int32_t(bounds.originX)),uint32_t(int32_t(bounds.originY)),dw,dh}};
    [encoder setViewport:bounds];
    [encoder setFragmentTexture:mid?middle:atlas atIndex:0];
    [encoder setFragmentBytes:panel length:sizeof(panel) atIndex:0];
    [encoder drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
}
}
