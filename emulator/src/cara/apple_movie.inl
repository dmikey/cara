// Shared Apple AVFoundation writer. Include once in each platform recorder.
#import <AVFoundation/AVFoundation.h>
#include <algorithm>
#include <chrono>
#include <cstring>
#include "native_mac/recording.h"

namespace Cara::Recording {
namespace {
using Clock = std::chrono::steady_clock;
dispatch_queue_t queue = dispatch_queue_create("cara.mp4", DISPATCH_QUEUE_SERIAL);
dispatch_semaphore_t pictures = dispatch_semaphore_create(3);
dispatch_semaphore_t sounds = dispatch_semaphore_create(32);
std::atomic<unsigned long> session{};
unsigned long serial;
NSURL *destination, *scratch;
AVAssetWriter* writer;
AVAssetWriterInput *video, *audio;
AVAssetWriterInputPixelBufferAdaptor* pixels;
Clock::time_point epoch;
NSString* failure;
int width, height;
int64_t audioEnd;
bool hasFrame;

bool Begin(int w, int h, Clock::time_point start) {
    const bool wide = w*9 == h*16;
    width = wide ? 1920 : w & ~1;
    height = wide ? 1080 : h & ~1;
    epoch = start;
    NSError* error = nil;
    writer = [[AVAssetWriter alloc] initWithURL:scratch fileType:AVFileTypeMPEG4 error:&error];
    if (!writer) { failure = error.localizedDescription ?: @"Cannot open MP4."; return false; }
    NSMutableDictionary* settings = [@{
        AVVideoCodecKey:AVVideoCodecTypeH264, AVVideoWidthKey:@(width), AVVideoHeightKey:@(height)} mutableCopy];
#if defined(CARA_IOS)
    if (wide) settings[AVVideoCompressionPropertiesKey]=@{
        AVVideoAllowFrameReorderingKey:@NO,
        AVVideoAverageBitRateKey:@12000000,
        AVVideoMaxKeyFrameIntervalDurationKey:@2,
        AVVideoProfileLevelKey:AVVideoProfileLevelH264MainAutoLevel};
#endif
    video = [AVAssetWriterInput assetWriterInputWithMediaType:AVMediaTypeVideo outputSettings:settings];
    audio = [AVAssetWriterInput assetWriterInputWithMediaType:AVMediaTypeAudio outputSettings:@{
        AVFormatIDKey:@(kAudioFormatMPEG4AAC), AVNumberOfChannelsKey:@2,
        AVSampleRateKey:@48000, AVEncoderBitRateKey:@128000}];
    video.expectsMediaDataInRealTime = audio.expectsMediaDataInRealTime = YES;
    pixels = [AVAssetWriterInputPixelBufferAdaptor assetWriterInputPixelBufferAdaptorWithAssetWriterInput:video
        sourcePixelBufferAttributes:@{(id)kCVPixelBufferPixelFormatTypeKey:@(kCVPixelFormatType_32BGRA),
        (id)kCVPixelBufferWidthKey:@(width), (id)kCVPixelBufferHeightKey:@(height)}];
    if (![writer canAddInput:video] || ![writer canAddInput:audio]) {
        failure = @"H.264 or AAC encoding is unavailable."; return false;
    }
    [writer addInput:video];
    [writer addInput:audio];
    if (![writer startWriting]) { failure = writer.error.localizedDescription ?: @"Cannot start encoder."; return false; }
    [writer startSessionAtSourceTime:kCMTimeZero];
    return true;
}

using Composer = bool (^)(NSData*, int, int, CVPixelBufferRef);
void Picture(NSData* data, int w, int h, Clock::time_point now, Composer compose = nullptr, CVPixelBufferRef repeated = nullptr) {
    if (failure || (!writer && !Begin(compose ? 1920 : w, compose ? 1080 : h, now))) return;
    if (!video.readyForMoreMediaData && !hasFrame) {
        // The first LCD image defines the beginning of the movie. Wait on the
        // encoder queue rather than silently replacing it with a later image.
        const auto deadline=Clock::now()+std::chrono::seconds(2);
        while (!video.readyForMoreMediaData && writer.status==AVAssetWriterStatusWriting &&
               Clock::now()<deadline)
            [NSThread sleepForTimeInterval:.005];
        if (!video.readyForMoreMediaData) {
            failure=writer.error.localizedDescription ?: @"The encoder could not accept the first frame.";
            return;
        }
    }
    if (!video.readyForMoreMediaData) return;
    CVPixelBufferRef buffer = nullptr;
    if (repeated) {
        buffer = CVPixelBufferRetain(repeated);
    } else if (!pixels.pixelBufferPool || CVPixelBufferPoolCreatePixelBuffer(nullptr,pixels.pixelBufferPool,&buffer)) {
        if (!hasFrame) failure = @"Could not allocate the first movie frame.";
        return;
    }
    // A retained immutable output only needs a new presentation time.
    if (!repeated && compose) {
        if (!compose(data, w, h, buffer)) {
            failure = @"Could not compose the game screens.";
            CVPixelBufferRelease(buffer);
            return;
        }
    } else if (!repeated) {
        if (CVPixelBufferLockBaseAddress(buffer,0)) {
            if (!hasFrame) failure = @"Could not access the first movie frame.";
            CVPixelBufferRelease(buffer);
            return;
        }
        const auto stride = CVPixelBufferGetBytesPerRow(buffer);
        auto* dst = static_cast<unsigned char*>(CVPixelBufferGetBaseAddress(buffer));
        auto* src = static_cast<const unsigned char*>(data.bytes);
        // GL rows start at the bottom. Keep the first frame's dimensions on resize.
        const double scale = std::min(double(width)/w, double(height)/h);
        const int dw = std::max(1,int(w*scale)), dh = std::max(1,int(h*scale));
        if (dw != width || dh != height) std::memset(dst,0,stride*height);
        for (int y=0; y<dh; ++y) {
            auto* row = dst + (y+(height-dh)/2)*stride + (width-dw)/2*4;
            auto* source = src + size_t(h-1-y*h/dh)*w*4;
#if defined(CARA_IOS)
            // GLES guarantees RGBA8 reads. Convert to the encoder's BGRA on its queue.
            for (int x=0;x<dw;++x) {
                const int offset = 4*(x*w/dw);
                row[4*x]=source[offset+2];
                row[4*x+1]=source[offset+1];
                row[4*x+2]=source[offset];
                row[4*x+3]=255;
            }
#else
            if (dw==w) std::memcpy(row,source,w*4);
            else for (int x=0;x<dw;++x) std::memcpy(row+x*4,source+(x*w/dw)*4,4);
#endif
        }
        CVPixelBufferUnlockBaseAddress(buffer,0);
    }
    auto time = CMTimeMake(std::chrono::duration_cast<std::chrono::microseconds>(now-epoch).count(),1000000);
    if (![pixels appendPixelBuffer:buffer withPresentationTime:time])
        failure = writer.error.localizedDescription ?: @"Video encoding failed.";
    else hasFrame = true;
    CVPixelBufferRelease(buffer);
}

void Sound(const void* bytes, size_t count, unsigned rate) {
    auto id = session.load();
    if (!id || !rate || !count || dispatch_semaphore_wait(sounds,DISPATCH_TIME_NOW)) return;
    auto now = Clock::now();
    NSData* copy = [[NSData alloc] initWithBytes:bytes length:count];
    dispatch_async(queue, ^{
        @autoreleasepool {
            if (session.load()==id && !failure && writer && audio.readyForMoreMediaData) {
                const auto frames = count/4;
                AudioStreamBasicDescription fmt{double(rate),kAudioFormatLinearPCM,
                    kAudioFormatFlagIsSignedInteger|kAudioFormatFlagIsPacked,4,1,4,2,16,0};
                CMAudioFormatDescriptionRef desc = nullptr;
                CMBlockBufferRef block = nullptr;
                CMSampleBufferRef sample = nullptr;
                auto pts = std::max<int64_t>(audioEnd, std::chrono::duration<double>(now-epoch).count()*rate);
                if (CMAudioFormatDescriptionCreate(nullptr,&fmt,0,nullptr,0,nullptr,nullptr,&desc) ||
                    CMBlockBufferCreateWithMemoryBlock(nullptr,nullptr,count,nullptr,nullptr,0,count,0,&block) ||
                    CMBlockBufferReplaceDataBytes(copy.bytes,block,0,count) ||
                    CMAudioSampleBufferCreateReadyWithPacketDescriptions(nullptr,block,desc,frames,CMTimeMake(pts,rate),nullptr,&sample) ||
                    ![audio appendSampleBuffer:sample])
                    failure = writer.error.localizedDescription ?: @"Audio encoding failed.";
                else audioEnd = pts+frames;
                if (sample) CFRelease(sample);
                if (desc) CFRelease(desc);
                if (block) CFRelease(block);
            }
        }
        dispatch_semaphore_signal(sounds);
    });
}

void Start(NSURL* url) {
    destination = url;
    scratch = [[url URLByDeletingLastPathComponent] URLByAppendingPathComponent:
        [NSString stringWithFormat:@".cara-%@.mp4", NSUUID.UUID.UUIDString]];
    session.store(++serial);
    audio_tap.store(Sound);
}
}

bool Active() { return session.load()!=0; }

static NSString* FinishMovie() {
    if (!Active()) return nil;
    audio_tap.store(nullptr);
    dispatch_sync(queue, ^{
        session.store(0);
        if (!hasFrame && !failure) failure = @"No frames were recorded.";
        if (!failure) {
            [video markAsFinished];
            [audio markAsFinished];
            auto done = dispatch_semaphore_create(0);
            [writer finishWritingWithCompletionHandler:^{ dispatch_semaphore_signal(done); }];
            dispatch_semaphore_wait(done,DISPATCH_TIME_FOREVER);
            if (writer.status!=AVAssetWriterStatusCompleted)
                failure = writer.error.localizedDescription ?: @"Could not finalize MP4.";
        } else if (writer.status==AVAssetWriterStatusWriting) [writer cancelWriting];
        writer=nil; video=nil; audio=nil; pixels=nil; audioEnd=0; hasFrame=false;
    });
    NSFileManager* fm = NSFileManager.defaultManager;
    if (failure) [fm removeItemAtURL:scratch error:nil];
    else {
        NSError* error = nil;
        BOOL saved = [fm fileExistsAtPath:destination.path] ?
            [fm replaceItemAtURL:destination withItemAtURL:scratch backupItemName:nil options:0 resultingItemURL:nil error:&error] :
            [fm moveItemAtURL:scratch toURL:destination error:&error];
        if (!saved) failure = [NSString stringWithFormat:@"%@\nMovie retained at %@",error.localizedDescription,scratch.path];
    }
    NSString* message = failure;
    failure=nil; destination=nil; scratch=nil;
    return message;
}

}
