// SPDX-License-Identifier: GPL-2.0-or-later
// Owned by the serial movie writer. The GLES producer has already fenced the LCDs.
struct MovieCompositor {
    id<MTLDevice> device;
    id<MTLCommandQueue> queue;
    id<MTLComputePipelineState> pipeline;
    id<MTLTexture> borderMap, maskMap, barMap;
    UIImage* uploadedBar;
    CVMetalTextureCacheRef cache{};
    bool failed{};
    std::atomic<bool> ready{};
    std::atomic<uint64_t> buildNs{};
    ~MovieCompositor() { if (cache) CFRelease(cache); }

    id<MTLTexture> Upload(UIImage* image) {
        CGImageRef cg=image.CGImage;
        if (!cg) return nil;
        size_t w=CGImageGetWidth(cg), h=CGImageGetHeight(cg);
        CGColorSpaceRef cs=CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
        CGContextRef ctx=CGBitmapContextCreate(nullptr,w,h,8,w*4,cs,
            kCGBitmapByteOrder32Big | (uint32_t)kCGImageAlphaPremultipliedLast);
        CGColorSpaceRelease(cs);
        if (!ctx) return nil;
        CGContextDrawImage(ctx,CGRectMake(0,0,w,h),cg);
        auto desc=[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm
            width:w height:h mipmapped:NO];
        desc.storageMode=MTLStorageModeShared;
        desc.usage=MTLTextureUsageShaderRead;
        id<MTLTexture> texture=[device newTextureWithDescriptor:desc];
        [texture replaceRegion:MTLRegionMake2D(0,0,w,h) mipmapLevel:0
            withBytes:CGBitmapContextGetData(ctx) bytesPerRow:w*4];
        CGContextRelease(ctx);
        return texture;
    }

    bool Prepare() {
        device=MTLCreateSystemDefaultDevice();
        queue=[device newCommandQueue];
        if (!queue || CVMetalTextureCacheCreate(nullptr,nullptr,device,nullptr,&cache)) return false;
        static const char source[]=R"msl(
#include <metal_stdlib>
using namespace metal;
kernel void movie(texture2d<half> lcd [[texture(0)]],
                  texture2d<half,access::write> dst [[texture(1)]],
                  texture2d<half,access::read> frame [[texture(2)]],
                  texture2d<half,access::read> mask [[texture(3)]],
                  texture2d<half,access::read> bar [[texture(4)]],
                  constant uint2& layout [[buffer(0)]], uint2 p [[thread_position_in_grid]]) {
    constexpr sampler bilinear(coord::normalized, address::clamp_to_edge, filter::linear);
    constexpr sampler point(coord::normalized, address::clamp_to_edge, filter::nearest);
    float2 halfPixel=0.5f/float2(lcd.get_width(),lcd.get_height());
    half3 color=half3(0.035h,0.047h,0.065h);
    if (p.x>=60 && p.x<1860) {
        float2 uv=(float2(p)+float2(-59.5f,0.5f))/float2(1800,2160);
        uv.y=min(uv.y,0.5f-halfPixel.y);
        color=lcd.get_width()==400 ? lcd.sample(point,uv).rgb : lcd.sample(bilinear,uv).rgb;
    }
    uint2 b=p-uint2(layout.x-32,716);
    if (b.x<464 && b.y<364) {
        half4 edge=frame.read(b);
        color=edge.rgb+color*(1.0h-edge.a);
        uint2 t=b-32u;
        if (t.x<400 && t.y<300) {
            float2 uv=(float2(t)+0.5f)/float2(500,600)+float2(0.1f,0.5f);
            uv=clamp(uv,float2(0.1f,0.5f)+halfPixel,float2(0.9f,1.0f)-halfPixel);
            half3 inset=lcd.get_width()==400 ? lcd.sample(point,uv).rgb : lcd.sample(bilinear,uv).rgb;
            color=mix(color,inset,mask.read(t).a);
        }
    }
    uint2 s=p-uint2(88,26);
    if (s.x<layout.y && s.y<56) {
        half4 ink=bar.read(s);
        color=ink.rgb+color*(1.0h-ink.a);
    }
    dst.write(half4(color,1.0h),p);
}
)msl";
        NSError* err=nil;
        auto lib=[device newLibraryWithSource:[NSString stringWithUTF8String:source] options:nil error:&err];
        auto fn=[lib newFunctionWithName:@"movie"];
        if (fn) pipeline=[device newComputePipelineStateWithFunction:fn error:&err];
        if (!pipeline) { NSLog(@"Movie pipeline unavailable %@",err); return false; }
        return true;
    }

    struct View {
        CVMetalTextureRef ref{};
        ~View() { if (ref) CFRelease(ref); }
        id<MTLTexture> Open(CVMetalTextureCacheRef cache, CVPixelBufferRef px, MTLTextureUsage usage) {
            if (CVPixelBufferGetPixelFormatType(px)!=kCVPixelFormatType_32BGRA ||
                CVMetalTextureCacheCreateTextureFromImage(nullptr,cache,px,
                (__bridge CFDictionaryRef)@{(id)kCVMetalTextureUsage:@(usage)},MTLPixelFormatBGRA8Unorm,
                CVPixelBufferGetWidth(px),CVPixelBufferGetHeight(px),0,&ref)) return nil;
            return CVMetalTextureGetTexture(ref);
        }
    };

    bool Draw(CVPixelBufferRef src, CVPixelBufferRef dst, UIImage* hud) {
        if (failed || !ready.load(std::memory_order_acquire)) return false;
        if (!borderMap) borderMap=Upload(border);
        if (!maskMap) maskMap=Upload(mask);
        if (!borderMap || !maskMap) { failed=true; return false; }
        if (hud && hud!=uploadedBar) {
            barMap=Upload(hud);
            if (!barMap) { failed=true; return false; }
            uploadedBar=hud;
        }
        View input,output;
        auto inTex=input.Open(cache,src,MTLTextureUsageShaderRead);
        auto outTex=output.Open(cache,dst,MTLTextureUsageShaderWrite);
        if (!inTex || !outTex || outTex.width!=1920 || outTex.height!=1080) return false;
        auto cb=[queue commandBuffer];
        auto enc=[cb computeCommandEncoder];
        if (!enc) return false;
        [enc setComputePipelineState:pipeline];
        [enc setTexture:inTex atIndex:0];
        [enc setTexture:outTex atIndex:1];
        [enc setTexture:borderMap atIndex:2];
        [enc setTexture:maskMap atIndex:3];
        [enc setTexture:hud?barMap:maskMap atIndex:4];
        const uint32_t layout[]={insetLeft?32u:1488u,hud?uint32_t(barMap.width):0u};
        [enc setBytes:layout length:sizeof(layout) atIndex:0];
        [enc dispatchThreads:MTLSizeMake(1920,1080,1) threadsPerThreadgroup:MTLSizeMake(16,8,1)];
        [enc endEncoding];
        [cb commit];
        // AVFoundation must see finished pixels before append, and GLES cannot
        // reclaim the source slot until this command has completed.
        { MovieScope wait{gpuWait}; [cb waitUntilCompleted]; }
        if (cb.status!=MTLCommandBufferStatusCompleted) { failed=true; return false; }
        return true;
    }
};
