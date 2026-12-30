// SPDX-License-Identifier: GPL-2.0-or-later
// Private synthetic stage comparison. This does not run the emulator.
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#import <MetalFX/MetalFX.h>
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <vector>

static const char* kExpandSource = R"MSL(
#include <metal_stdlib>
using namespace metal;
kernel void ExpandPicaLCD(texture2d<float, access::read> source [[texture(0)]],
                          texture2d<float, access::write> output [[texture(1)]],
                          constant uint& factor [[buffer(0)]],
                          uint2 coordinate [[thread_position_in_grid]]) {
    if ((factor != 2 && factor != 4) ||
        coordinate.x >= output.get_width() || coordinate.y >= output.get_height()) return;
    const uint2 target(uint2(output.get_width(), output.get_height()) / factor);
    const uint2 extent(source.get_width(), source.get_height());
    const uint2 texel = min((coordinate / factor) * extent / target, extent - 1);
    output.write(source.read(texel), coordinate);
}
)MSL";

static double Percentile(std::vector<double> values, double fraction) {
    std::sort(values.begin(), values.end());
    return values[std::min(values.size() - 1, size_t((values.size() - 1) * fraction))];
}

int main(void) {
    @autoreleasepool {
        id<MTLDevice> device = MTLCreateSystemDefaultDevice();
        if (!device || ![MTLFXSpatialScalerDescriptor supportsDevice:device]) return 2;
        NSError* error = nil;
        id<MTLLibrary> library = [device newLibraryWithSource:@(kExpandSource) options:nil error:&error];
        id<MTLComputePipelineState> nearest =
            [device newComputePipelineStateWithFunction:[library newFunctionWithName:@"ExpandPicaLCD"] error:&error];
        if (!nearest) { fprintf(stderr, "%s\n", error.localizedDescription.UTF8String); return 3; }
        id<MTLCommandQueue> queue = [device newCommandQueue];
        constexpr NSUInteger w = 240, h = 400;
        MTLTextureDescriptor* inputDesc = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm
                                      width:w height:h mipmapped:NO];
        inputDesc.storageMode = MTLStorageModeShared;
        inputDesc.usage = MTLTextureUsageShaderRead;
        id<MTLTexture> input = [device newTextureWithDescriptor:inputDesc];
        std::vector<unsigned char> pixels(w * h * 4);
        for (NSUInteger y = 0; y < h; ++y) for (NSUInteger x = 0; x < w; ++x) {
            const NSUInteger p = 4 * (y * w + x);
            pixels[p] = (x / 13) % 2 ? 245 : 22;
            pixels[p + 1] = (y / 11) % 2 ? 184 : 31;
            pixels[p + 2] = (x + y) % 101;
            pixels[p + 3] = 255;
        }
        [input replaceRegion:MTLRegionMake2D(0, 0, w, h) mipmapLevel:0 withBytes:pixels.data() bytesPerRow:4*w];
        for (NSUInteger factor : {2u, 4u}) {
            MTLFXSpatialScalerDescriptor* sd = [MTLFXSpatialScalerDescriptor new];
            sd.colorTextureFormat = MTLPixelFormatRGBA8Unorm;
            sd.outputTextureFormat = MTLPixelFormatRGBA8Unorm;
            sd.inputWidth = w; sd.inputHeight = h;
            sd.outputWidth = w * factor; sd.outputHeight = h * factor;
            id<MTLFXSpatialScaler> scaler = [sd newSpatialScalerWithDevice:device];
            if (!scaler) return 4;
            MTLTextureDescriptor* od = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm
                                      width:w * factor height:h * factor mipmapped:NO];
            od.storageMode = MTLStorageModePrivate;
            od.usage = scaler.outputTextureUsage | MTLTextureUsageShaderRead;
            id<MTLTexture> fxOut = [device newTextureWithDescriptor:od];
            id<MTLTexture> nearestOut = [device newTextureWithDescriptor:od];
            scaler.colorTexture = input; scaler.outputTexture = fxOut;
            scaler.inputContentWidth = w; scaler.inputContentHeight = h;
            auto run = [&](bool fx) -> double {
                id<MTLCommandBuffer> cmd = [queue commandBuffer];
                auto start = std::chrono::steady_clock::now();
                if (fx) [scaler encodeToCommandBuffer:cmd];
                else {
                    id<MTLComputeCommandEncoder> enc = [cmd computeCommandEncoder];
                    [enc setComputePipelineState:nearest];
                    [enc setTexture:input atIndex:0]; [enc setTexture:nearestOut atIndex:1];
                    unsigned value = unsigned(factor);
                    [enc setBytes:&value length:sizeof(value) atIndex:0];
                    [enc dispatchThreadgroups:MTLSizeMake((w*factor + 7)/8, (h*factor + 7)/8, 1)
                            threadsPerThreadgroup:MTLSizeMake(8,8,1)];
                    [enc endEncoding];
                }
                [cmd commit]; [cmd waitUntilCompleted];
                if (cmd.status != MTLCommandBufferStatusCompleted) {
                    fprintf(stderr, "%s\n", cmd.error.localizedDescription.UTF8String); return -1;
                }
                const double gpu = (cmd.GPUEndTime - cmd.GPUStartTime) * 1000.;
                const double wall = std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
                return gpu > 0 ? gpu : wall;
            };
            // Warm the compiler and alternate order to avoid a one-sided warm cache.
            for (int i = 0; i < 8; ++i) { if (run(i & 1) < 0) return 5; }
            std::vector<double> fxMs, nearestMs;
            for (int i = 0; i < 40; ++i) {
                double a = run(i & 1), b = run(!(i & 1));
                if (a < 0 || b < 0) return 5;
                (i & 1 ? fxMs : nearestMs).push_back(a);
                (i & 1 ? nearestMs : fxMs).push_back(b);
            }
            auto copy = [&](id<MTLTexture> source) {
                MTLTextureDescriptor* rd = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm
                                      width:w*factor height:h*factor mipmapped:NO];
                rd.storageMode = MTLStorageModeShared;
                rd.usage = MTLTextureUsageShaderRead;
                id<MTLTexture> dest = [device newTextureWithDescriptor:rd];
                id<MTLCommandBuffer> cmd = [queue commandBuffer];
                id<MTLBlitCommandEncoder> blit = [cmd blitCommandEncoder];
                [blit copyFromTexture:source sourceSlice:0 sourceLevel:0 sourceOrigin:MTLOriginMake(0,0,0)
                          sourceSize:MTLSizeMake(w*factor,h*factor,1) toTexture:dest destinationSlice:0
                    destinationLevel:0 destinationOrigin:MTLOriginMake(0,0,0)];
                [blit endEncoding]; [cmd commit]; [cmd waitUntilCompleted];
                std::vector<unsigned char> bytes(w*h*factor*factor*4);
                [dest getBytes:bytes.data() bytesPerRow:w*factor*4
                    fromRegion:MTLRegionMake2D(0,0,w*factor,h*factor) mipmapLevel:0];
                return bytes;
            };
            auto a = copy(fxOut), b = copy(nearestOut);
            size_t different = 0;
            for (size_t i = 0; i < a.size(); i += 4)
                different += (a[i] != b[i] || a[i+1] != b[i+1] || a[i+2] != b[i+2] || a[i+3] != b[i+3]);
            printf("%lux M1 GPU stage ms: MetalFX p50=%.4f p99=%.4f; Cara nearest p50=%.4f p99=%.4f; different_pixels=%zu/%zu\n",
                   (unsigned long)factor, Percentile(fxMs,.5), Percentile(fxMs,.99),
                   Percentile(nearestMs,.5), Percentile(nearestMs,.99), different, a.size()/4);
        }
    }
    return 0;
}
