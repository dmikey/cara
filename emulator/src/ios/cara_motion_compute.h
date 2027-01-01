// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#import <Metal/Metal.h>
namespace Cara::Motion {
struct Compute {
    id<MTLComputePipelineState> search = nil, warp = nil;
    id<MTLTexture> forward = nil, reverse = nil, middle = nil;
    bool init(id<MTLDevice> gpu, id<MTLLibrary> lib, NSError** error) {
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
        middle = texture(400,240,MTLPixelFormatBGRA8Unorm);
        return warp && forward && reverse && middle;
    }
    bool encode(id<MTLCommandBuffer> cmd, id<MTLTexture> a, id<MTLTexture> b) {
        if (!cmd || !middle || a.width!=400 || (a.height!=240 && a.height!=480) ||
            a.width!=b.width || a.height!=b.height) return false;
        auto e = [cmd computeCommandEncoder];
        if (!e) return false;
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
        [e dispatchThreads:MTLSizeMake(400,240,1) threadsPerThreadgroup:MTLSizeMake(8,8,1)];
        [e endEncoding];
        return true;
    }
};
}

namespace Cara::Motion {
// UV origin is lower-left. Only the upper LCD can use the generated image.
inline void drawPanel(id<MTLRenderCommandEncoder> encoder, id<MTLTexture> atlas,
                      id<MTLTexture> middle, unsigned screen, MTLViewport bounds) {
    const bool mid=screen==0 && middle!=nil;
    const uint32_t rect[]={screen?40u:0u,screen||mid?0u:240u,screen?320u:400u,240u};
    [encoder setViewport:bounds];
    [encoder setFragmentTexture:mid?middle:atlas atIndex:0];
    [encoder setFragmentBytes:rect length:sizeof(rect) atIndex:0];
    [encoder drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
}
}
