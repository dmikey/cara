// Test the iPad encoder input on a Mac without UIKit or an attached device.
// clang++ -std=c++20 -fobjc-arc tests/apple_movie_rgba_test.mm -framework AVFoundation \
//   -framework Foundation -framework CoreMedia -framework CoreVideo -o movie-test
#define CARA_IOS 1
#include "../emulator/src/cara/apple_movie.inl"
#include <thread>

int main(int argc, char** argv) {
    @autoreleasepool {
        if (argc != 2) return 2;
        NSURL* url = [NSURL fileURLWithPath:[NSString stringWithUTF8String:argv[1]]];
        if ([NSFileManager.defaultManager fileExistsAtPath:url.path]) return 3;
        constexpr int w = 800, h = 960;
        NSMutableData* image = [NSMutableData dataWithLength:w*h*4];
        auto* rgba = static_cast<unsigned char*>(image.mutableBytes);
        for (int pixel = 0; pixel < w*h; ++pixel) {
            rgba[4*pixel + (pixel < w*h/2 ? 2 : 0)] = 255; // blue bottom, red top
            rgba[4*pixel + 3] = 255;
        }
        using namespace Cara::Recording;
        Start(url);
        for (int frame = 0; frame < 30; ++frame) {
            dispatch_sync(queue, ^{ Cara::Recording::Picture(image, w, h, Clock::now()); });
            short samples[1024]{};
            audio_tap.load()(samples, sizeof(samples), 32728);
            std::this_thread::sleep_for(std::chrono::milliseconds(16));
        }
        if (NSString* error = FinishMovie()) {
            NSLog(@"%@", error);
            return 4;
        }
        return Active() || audio_tap.load() ? 5 : 0;
    }
}
