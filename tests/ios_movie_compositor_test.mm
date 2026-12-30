// SPDX-License-Identifier: GPL-2.0-or-later
// Run on a Metal-capable Mac. Supply solid artwork in place of UIKit.
#ifdef NDEBUG
#error This test requires assertions.
#endif
#import <CoreGraphics/CoreGraphics.h>
#import <CoreVideo/CoreVideo.h>
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#include <atomic>
#include <cassert>
#include <initializer_list>
@interface UIImage : NSObject
@property CGImageRef CGImage;
@end
@implementation UIImage
- (void)dealloc {
  CGImageRelease(_CGImage);
}
@end
UIImage *border, *mask;
int gpuWait;
struct MovieScope {
  int x;
};
bool insetLeft;
#include "../emulator/src/ios/movie_compositor.inl"
UIImage *map(int w, int h) {
  auto cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
  auto c = CGBitmapContextCreate(nullptr, w, h, 8, 4 * w, cs,
                                 kCGImageAlphaPremultipliedLast);
  CGContextSetRGBFillColor(c, 0, 0, 1, 1);
  CGContextFillRect(c, CGRectMake(0, 0, w, h));
  auto m = [UIImage new];
  m.CGImage = CGBitmapContextCreateImage(c);
  CGContextRelease(c);
  CGColorSpaceRelease(cs);
  return m;
}
CVPixelBufferRef buf(int w, int h) {
  CVPixelBufferRef b = nullptr;
  assert(!CVPixelBufferCreate(
      nil, w, h, kCVPixelFormatType_32BGRA, (__bridge CFDictionaryRef) @{
        (id)kCVPixelBufferIOSurfacePropertiesKey : @{},
        (id)kCVPixelBufferMetalCompatibilityKey : @YES
      },
      &b));
  return b;
}
int main() {
  @autoreleasepool {
    border = map(464, 364);
    mask = map(400, 300);
    auto hud = map(300, 56);
    MovieCompositor pipe{};
    assert(pipe.Prepare());
    auto dst = buf(1920, 1080);
    for (int scale : {1, 2}) {
      auto src = buf(400 * scale, 480 * scale);
      CVPixelBufferLockBaseAddress(src, 0);
      for (int y = 0; y < 480 * scale; y++) {
        auto row = (uint32_t *)((char *)CVPixelBufferGetBaseAddress(src) +
                                y * CVPixelBufferGetBytesPerRow(src));
        for (int x = 0; x < 400 * scale; x++)
          row[x] = y < 240 * scale ? 0xffff0000 : 0xff00ff00;
      }
      CVPixelBufferUnlockBaseAddress(src, 0);
      pipe.ready.store(false);
      assert(!pipe.Draw(src, dst, nil));
      pipe.ready.store(true);
      for (bool left : {false, true})
        for (bool show : {false, true}) {
          insetLeft = left;
          assert(pipe.Draw(src, dst, show ? hud : nil));
          CVPixelBufferLockBaseAddress(dst, kCVPixelBufferLock_ReadOnly);
          auto at = [&](int x, int y) {
            return ((uint32_t *)((char *)CVPixelBufferGetBaseAddress(dst) +
                                 y * CVPixelBufferGetBytesPerRow(dst)))[x];
          };
          assert(at(60, 0) == 0xffff0000);
          assert(at(960, 1079) == 0xffff0000);
          assert(at(960, 540) == 0xffff0000);
          assert(at(left ? 200 : 1600, 800) == 0xff00ff00);
          assert(at(100, 32) == (show ? 0xff0000ff : 0xffff0000));
          CVPixelBufferUnlockBaseAddress(dst, kCVPixelBufferLock_ReadOnly);
        }
      CVPixelBufferRelease(src);
    }
    CVPixelBufferRelease(dst);
    puts("8 layouts passed");
  }
}
