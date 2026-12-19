// Mac gameplay capture. Only Cara's back buffer and SDL mix enter the movie.
#define GL_SILENCE_DEPRECATION
#import <AppKit/AppKit.h>
#import <AVFoundation/AVFoundation.h>
#import <OpenGL/gl3.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
#include "recording.h"
#include <algorithm>
#include <chrono>
#include <cstring>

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

void Report(NSString* reason) {
    NSAlert* alert = [NSAlert new];
    alert.messageText = @"Could not save recording";
    alert.informativeText = reason;
    [alert runModal];
}

bool Begin(int w, int h, Clock::time_point start) {
    const bool wide = w*9 == h*16;
    width = wide ? 1920 : w & ~1;
    height = wide ? 1080 : h & ~1;
    epoch = start;
    NSError* error = nil;
    writer = [[AVAssetWriter alloc] initWithURL:scratch fileType:AVFileTypeMPEG4 error:&error];
    if (!writer) { failure = error.localizedDescription ?: @"Cannot open MP4."; return false; }
    video = [AVAssetWriterInput assetWriterInputWithMediaType:AVMediaTypeVideo outputSettings:@{
        AVVideoCodecKey:AVVideoCodecTypeH264, AVVideoWidthKey:@(width), AVVideoHeightKey:@(height)}];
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

void Picture(NSData* data, int w, int h, Clock::time_point now) {
    if (failure || (!writer && !Begin(w,h,now)) || !video.readyForMoreMediaData) return;
    CVPixelBufferRef buffer = nullptr;
    if (!pixels.pixelBufferPool || CVPixelBufferPoolCreatePixelBuffer(nullptr,pixels.pixelBufferPool,&buffer)) return;
    if (CVPixelBufferLockBaseAddress(buffer,0)) { CVPixelBufferRelease(buffer); return; }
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
        if (dw==w) std::memcpy(row,source,w*4);
        else for (int x=0;x<dw;++x) std::memcpy(row+x*4,source+(x*w/dw)*4,4);
    }
    CVPixelBufferUnlockBaseAddress(buffer,0);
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

void Present(int w, int h, bool wide) {
    const auto id = session.load();
    if (!id || w<2 || h<2 || dispatch_semaphore_wait(pictures,DISPATCH_TIME_NOW)) return;
    @autoreleasepool {
        const int unit = std::min(w/16,h/9);
        int x=0, y=0;
        if (wide && unit >= 2) {
            x=(w-unit*16)/2;
            y=h-unit*9-(h-unit*9)/2;
            w=unit*16; h=unit*9;
        }
        auto now = Clock::now();
        NSMutableData* data = [[NSMutableData alloc] initWithLength:size_t(w)*h*4];
        GLint fbo, buffer, pack, align, length, rows, skip;
        glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&fbo);
        glBindFramebuffer(GL_READ_FRAMEBUFFER,0);
        glGetIntegerv(GL_READ_BUFFER,&buffer);
        glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING,&pack);
        glGetIntegerv(GL_PACK_ALIGNMENT,&align);
        glGetIntegerv(GL_PACK_ROW_LENGTH,&length);
        glGetIntegerv(GL_PACK_SKIP_ROWS,&rows);
        glGetIntegerv(GL_PACK_SKIP_PIXELS,&skip);
        glBindBuffer(GL_PIXEL_PACK_BUFFER,0);
        glReadBuffer(GL_BACK);
        glPixelStorei(GL_PACK_ALIGNMENT,4);
        glPixelStorei(GL_PACK_ROW_LENGTH,0);
        glPixelStorei(GL_PACK_SKIP_ROWS,0);
        glPixelStorei(GL_PACK_SKIP_PIXELS,0);
        glReadPixels(x,y,w,h,GL_BGRA,GL_UNSIGNED_BYTE,data.mutableBytes);
        glPixelStorei(GL_PACK_SKIP_PIXELS,skip);
        glPixelStorei(GL_PACK_SKIP_ROWS,rows);
        glPixelStorei(GL_PACK_ROW_LENGTH,length);
        glPixelStorei(GL_PACK_ALIGNMENT,align);
        glReadBuffer(buffer);
        glBindBuffer(GL_PIXEL_PACK_BUFFER,pack);
        glBindFramebuffer(GL_READ_FRAMEBUFFER,fbo);
        dispatch_async(queue, ^{
            @autoreleasepool { if (session.load()==id) Picture(data,w,h,now); }
            dispatch_semaphore_signal(pictures);
        });
    }
}

void Stop() {
    if (!Active()) return;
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
    if (message) Report(message);
}

void Toggle() {
    if (Active()) { Stop(); return; }
    NSSavePanel* panel = [NSSavePanel savePanel];
    panel.allowedContentTypes = @[UTTypeMPEG4Movie];
    panel.nameFieldStringValue = @"Cara Gameplay.mp4";
    if ([panel runModal]==NSModalResponseOK) Start(panel.URL);
}
}

// Draw before reading back the frame. Scissored spans keep this overlay
// independent of guest shaders, textures and vertex-array bindings.
void Cara::Recording::DrawFPS(int width, int height, bool wide, int fps) {
    const int unit = std::min(width/16,height/9);
    const int scale = std::clamp((wide ? unit*9 : height)/300,1,6);
    const int x = (wide ? (width-unit*16)/2 : 0)+4*scale;
    const int y = height-(wide ? (height-unit*9)/2 : 0)-4*scale;
    if (width < x+34*scale || y < 9*scale) return;
    GLint fbo, box[4];
    GLboolean mask[4];
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&fbo);
    glGetIntegerv(GL_SCISSOR_BOX,box);
    glGetBooleanv(GL_COLOR_WRITEMASK,mask);
    const auto scissor = glIsEnabled(GL_SCISSOR_TEST);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER,0);
    glEnable(GL_SCISSOR_TEST);
    glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
    auto span = [&](int left,int top,int w,int h,const GLfloat* color) {
        glScissor(x+left*scale,y-(top+h)*scale,w*scale,h*scale);
        glClearBufferfv(GL_COLOR,0,color);
    };
    constexpr GLfloat bg[]{.044f,.063f,.086f,1}, number[]{.35f,.95f,.74f,1}, label[]{.91f,.94f,.98f,1};
    constexpr unsigned char font[][5] = {
        {7,5,5,5,7},{2,6,2,2,7},{7,1,7,4,7},{7,1,7,1,7},{5,5,7,1,1},
        {7,4,7,1,7},{7,4,7,5,7},{7,1,1,1,1},{7,5,7,5,7},{7,5,7,1,7},
        {7,4,6,4,4},{7,5,7,4,4},{7,4,7,1,7}};
    int glyphs[]{fps/100,fps/10%10,fps%10,10,11,12};
    int first = fps>=100 ? 0 : fps>=10 ? 1 : 2;
    span(0,0,29-4*first,9,bg);
    for (int i=first;i<6;++i) {
        for (int row=0;row<5;++row) {
            unsigned bits = font[glyphs[i]][row];
            for (int col=0;col<3;) {
                if (!(bits & (4>>col))) { ++col; continue; }
                int start=col++;
                while (col<3 && (bits & (4>>col))) ++col;
                span(2+(i-first)*4+(i>=3?2:0)+start,2+row,col-start,1,i<3?number:label);
            }
        }
    }
    glColorMask(mask[0],mask[1],mask[2],mask[3]);
    glScissor(box[0],box[1],box[2],box[3]);
    if (!scissor) glDisable(GL_SCISSOR_TEST);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER,fbo);
}
