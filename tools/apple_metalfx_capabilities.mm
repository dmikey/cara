// SPDX-License-Identifier: GPL-2.0-or-later
// Build: xcrun clang++ -fobjc-arc -mmacosx-version-min=15.0 \
//   -framework Foundation -framework Metal -framework MetalFX \
//   tools/apple_metalfx_capabilities.mm -o /tmp/cara-metalfx-capabilities
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#import <MetalFX/MetalFX.h>
#include <vector>

int main(void) {
    @autoreleasepool {
        NSArray<id<MTLDevice>> *devices = MTLCopyAllDevices();
        if (devices.count == 0) {
            fputs("No Metal device visible to this process.\n", stderr);
            return 2;
        }
        for (id<MTLDevice> device in devices) {
            printf("GPU: %s\n", device.name.UTF8String);
            if (@available(macOS 26.0, *)) {
                const BOOL spatial = [MTLFXSpatialScalerDescriptor supportsDevice:device];
                const BOOL temporal = [MTLFXTemporalScalerDescriptor supportsDevice:device];
                const BOOL frame = [MTLFXFrameInterpolatorDescriptor supportsDevice:device];
                printf("MetalFX spatial=%s temporal=%s frame-interpolation=%s\n",
                       spatial ? "yes" : "no", temporal ? "yes" : "no", frame ? "yes" : "no");
                if (!frame) continue;
                constexpr NSUInteger width = 400, height = 240;
                MTLFXFrameInterpolatorDescriptor *desc = [MTLFXFrameInterpolatorDescriptor new];
                desc.colorTextureFormat = MTLPixelFormatBGRA8Unorm;
                desc.outputTextureFormat = MTLPixelFormatBGRA8Unorm;
                desc.depthTextureFormat = MTLPixelFormatR32Float;
                desc.motionTextureFormat = MTLPixelFormatRG16Float;
                desc.uiTextureFormat = MTLPixelFormatBGRA8Unorm;
                desc.inputWidth = width;
                desc.inputHeight = height;
                desc.outputWidth = width;
                desc.outputHeight = height;
                id<MTLFXFrameInterpolator> fx = [desc newFrameInterpolatorWithDevice:device];
                printf("400x240 interpolator=%s\n", fx ? "created" : "unavailable");
                if (!fx) continue;
                printf("required texture usage: color=0x%lx depth=0x%lx motion=0x%lx UI=0x%lx output=0x%lx\n",
                       (unsigned long)fx.colorTextureUsage,
                       (unsigned long)fx.depthTextureUsage,
                       (unsigned long)fx.motionTextureUsage,
                       (unsigned long)fx.uiTextureUsage,
                       (unsigned long)fx.outputTextureUsage);
                auto texture = ^id<MTLTexture>(MTLPixelFormat format, MTLTextureUsage usage,
                                              MTLStorageMode storage) {
                    MTLTextureDescriptor *d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:format
                                      width:width height:height mipmapped:NO];
                    d.usage = usage;
                    d.storageMode = storage;
                    return [device newTextureWithDescriptor:d];
                };
                id<MTLTexture> color = texture(desc.colorTextureFormat, fx.colorTextureUsage, MTLStorageModeShared);
                id<MTLTexture> previous = texture(desc.colorTextureFormat, fx.colorTextureUsage, MTLStorageModeShared);
                id<MTLTexture> depth = texture(desc.depthTextureFormat, fx.depthTextureUsage, MTLStorageModeShared);
                id<MTLTexture> motion = texture(desc.motionTextureFormat, fx.motionTextureUsage, MTLStorageModeShared);
                id<MTLTexture> output = texture(desc.outputTextureFormat, fx.outputTextureUsage, MTLStorageModePrivate);
                id<MTLTexture> readback = texture(desc.outputTextureFormat, MTLTextureUsageShaderRead, MTLStorageModeShared);
                if (!color || !previous || !depth || !motion || !output || !readback) {
                    fputs("Could not allocate probe textures.\n", stderr);
                    return 3;
                }
                const MTLRegion region = MTLRegionMake2D(0, 0, width, height);
                std::vector<unsigned char> pixels(width * height * 4, 0);
                for (NSUInteger i = 0; i < width * height; ++i) {
                    pixels[4 * i] = 12; pixels[4 * i + 1] = 34;
                    pixels[4 * i + 2] = 56; pixels[4 * i + 3] = 255;
                }
                std::vector<float> depth_pixels(width * height, 0.5f);
                std::vector<unsigned short> motion_pixels(width * height * 2, 0);
                [color replaceRegion:region mipmapLevel:0 withBytes:pixels.data() bytesPerRow:width * 4];
                [previous replaceRegion:region mipmapLevel:0 withBytes:pixels.data() bytesPerRow:width * 4];
                [depth replaceRegion:region mipmapLevel:0 withBytes:depth_pixels.data() bytesPerRow:width * 4];
                [motion replaceRegion:region mipmapLevel:0 withBytes:motion_pixels.data() bytesPerRow:width * 4];
                fx.colorTexture = color;
                fx.prevColorTexture = previous;
                fx.depthTexture = depth;
                fx.motionTexture = motion;
                fx.outputTexture = output;
                fx.motionVectorScaleX = 1.f;
                fx.motionVectorScaleY = 1.f;
                fx.deltaTime = 1.f / 30.f;
                fx.nearPlane = 0.1f;
                fx.farPlane = 100.f;
                fx.fieldOfView = 60.f;
                fx.aspectRatio = float(width) / float(height);
                fx.shouldResetHistory = YES;
                id<MTLCommandQueue> queue = [device newCommandQueue];
                id<MTLCommandBuffer> cmd = [queue commandBuffer];
                [fx encodeToCommandBuffer:cmd];
                id<MTLBlitCommandEncoder> blit = [cmd blitCommandEncoder];
                [blit copyFromTexture:output sourceSlice:0 sourceLevel:0 sourceOrigin:MTLOriginMake(0, 0, 0)
                          sourceSize:MTLSizeMake(width, height, 1) toTexture:readback destinationSlice:0
                    destinationLevel:0 destinationOrigin:MTLOriginMake(0, 0, 0)];
                [blit endEncoding];
                [cmd commit];
                [cmd waitUntilCompleted];
                printf("synthetic stationary-frame encode=%s\n",
                       cmd.status == MTLCommandBufferStatusCompleted ? "completed" : "failed");
                if (cmd.error) fprintf(stderr, "MetalFX error: %s\n", cmd.error.localizedDescription.UTF8String);
                if (cmd.status != MTLCommandBufferStatusCompleted) return 4;
                std::vector<unsigned char> result(width * height * 4);
                [readback getBytes:result.data() bytesPerRow:width * 4 fromRegion:region mipmapLevel:0];
                printf("synthetic output center BGRA=%u,%u,%u,%u\n",
                       result[4 * (width * (height / 2) + width / 2)],
                       result[4 * (width * (height / 2) + width / 2) + 1],
                       result[4 * (width * (height / 2) + width / 2) + 2],
                       result[4 * (width * (height / 2) + width / 2) + 3]);
            } else {
                puts("MetalFX frame interpolation requires macOS 26 or later.");
            }
        }
    }
    return 0;
}
