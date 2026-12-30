#define GLES_SILENCE_DEPRECATION
#import <OpenGLES/ES3/gl.h>
#import <OpenGLES/ES3/glext.h>
#import <UIKit/UIKit.h>
#import <CoreImage/CoreImage.h>
#import <Metal/Metal.h>
#include <memory>
#include "game_movie.h"
#include "cara/apple_movie.inl"

namespace Cara::Movie {
namespace {
std::atomic<bool> finishing{};
using Time = std::chrono::steady_clock;
static const bool profileMovie = std::getenv("CARA_PROFILE_MOVIE") != nullptr;
struct MovieTime {
    std::atomic<uint64_t> count{}, total{}, peak{};
    void add(Time::time_point start) {
        auto ns = uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(Time::now()-start).count());
        ++count;
        total += ns;
        // Single producer per stage.
        if (ns > peak.load()) peak.store(ns);
    }
    NSArray* report() {
        return @[@(count.exchange(0)), @(total.exchange(0)), @(peak.exchange(0))];
    }
};
MovieTime capture, retire, backlog, setup, compose, render, writerTail, finalize, compareLCD, reusedFrame;
static const bool reuseLCD = std::getenv("CARA_MOVIE_EXACT_REUSE") != nullptr;
CVPixelBufferRef previousOutput{};
NSMutableData* previousLCD;
NSString* previousBar;
struct MovieScope {
    MovieTime& time;
    Time::time_point begin = profileMovie ? Time::now() : Time::time_point{};
    ~MovieScope() { if (profileMovie) time.add(begin); }
};
// The session owns its composition until FinishMovie has drained the serial writer.
bool widescreen, insetLeft, includeStats, limitCapture;
CIContext* context;
UIImage *mask, *border, *bar;
NSString *stats, *drawnStats;

// Serial writer only. The source fence has signalled. Never retain a GL
// slot past this job, and never modify an output after handing it to AVFoundation.
bool SameLCD(CVPixelBufferRef src, int w, int h) {
    MovieScope check{compareLCD};
    if (w!=400 || h!=480 || CVPixelBufferIsPlanar(src) ||
        CVPixelBufferGetPixelFormatType(src)!=kCVPixelFormatType_32BGRA ||
        CVPixelBufferGetWidth(src)!=size_t(w) || CVPixelBufferGetHeight(src)!=size_t(h) ||
        CVPixelBufferLockBaseAddress(src,kCVPixelBufferLock_ReadOnly)) {
        previousLCD=nil;
        return false;
    }
    const auto* bytes=static_cast<const uint8_t*>(CVPixelBufferGetBaseAddress(src));
    const size_t pitch=CVPixelBufferGetBytesPerRow(src);
    const size_t row=w*4;
    bool equal=false;
    if (bytes && pitch>=row) {
        equal=previousOutput && previousLCD.length==row*h &&
            (!includeStats || stats==previousBar || [stats isEqualToString:previousBar]);
        if (!previousLCD) previousLCD=[NSMutableData dataWithLength:row*h];
        auto* copy=static_cast<uint8_t*>(previousLCD.mutableBytes);
        for (int y=0;copy && y<h;++y) {
            if (equal && !std::memcmp(copy+y*row,bytes+y*pitch,row)) continue;
            equal=false;
            std::memcpy(copy+y*row,bytes+y*pitch,row);
        }
        previousBar=stats;
    } else previousLCD=nil;
    CVPixelBufferUnlockBaseAddress(src,kCVPixelBufferLock_ReadOnly);
    return equal;
}

UIImage* Artwork(CGSize size, void (^paint)(CGContextRef)) {
    UIGraphicsImageRendererFormat* format=[UIGraphicsImageRendererFormat defaultFormat];
    format.scale=1;
    format.preferredRange=UIGraphicsImageRendererFormatRangeStandard;
    UIGraphicsImageRenderer* renderer=[[UIGraphicsImageRenderer alloc] initWithSize:size format:format];
    UIImage* image=[renderer imageWithActions:^(UIGraphicsImageRendererContext* c){ paint(c.CGContext); }];
    return image;
}

CIImage* Position(CIImage* image, CGRect crop, CGFloat x, CGFloat y, CGFloat scale) {
    if (scale>1 && crop.size.height==240) image=[image imageBySamplingNearest];
    return [[image imageByCroppingToRect:crop] imageByApplyingTransform:
        CGAffineTransformMake(scale,0,0,scale,x-crop.origin.x*scale,y-crop.origin.y*scale)];
}

MovieTime gpuWait, gpuPass;
static const bool useGPU=std::getenv("CARA_MOVIE_GPU") != nullptr;
#include "movie_compositor.inl"
std::shared_ptr<MovieCompositor> compositor;

bool Compose(NSData* data, int w, int h, CVPixelBufferRef buffer, CVPixelBufferRef shared) {
    if (w<=0 || w%400 || h!=w/400*480 || (!shared && data.length!=size_t(w)*h*4)) return false;
    MovieScope compositionTime{compose};
    const int factor=w/400;
    if (!mask || !border) {
        mask=Artwork(CGSizeMake(400,300),^(CGContextRef) {
            [UIColor.whiteColor setFill];
            [[UIBezierPath bezierPathWithRoundedRect:CGRectMake(0,0,400,300) cornerRadius:16] fill];
        });
        border=Artwork(CGSizeMake(464,364),^(CGContextRef c) {
            CGContextSetShadowWithColor(c,CGSizeMake(0,5),16,UIColor.blackColor.CGColor);
            [[UIColor colorWithWhite:1 alpha:.9] setFill];
            [[UIBezierPath bezierPathWithRoundedRect:CGRectMake(29,29,406,306) cornerRadius:19] fill];
        });
    }
    if (!mask || !border) return false;
    if (includeStats && stats) {
        if (![drawnStats isEqual:stats]) {
            drawnStats=stats;
            NSDictionary* style=@{NSFontAttributeName:[UIFont monospacedDigitSystemFontOfSize:27 weight:UIFontWeightSemibold],
                                  NSForegroundColorAttributeName:UIColor.whiteColor};
            CGFloat width=ceil([stats sizeWithAttributes:style].width)+40;
            bar=Artwork(CGSizeMake(width,56),^(CGContextRef) {
                [[UIColor colorWithWhite:.04 alpha:.84] setFill];
                [[UIBezierPath bezierPathWithRoundedRect:CGRectMake(0,0,width,56) cornerRadius:14] fill];
                [stats drawAtPoint:CGPointMake(20,11) withAttributes:style];
            });
        }
    }
    if (shared && compositor && compositor->ready.load(std::memory_order_acquire)) {
        MovieScope pass{gpuPass};
        if (compositor->Draw(shared,buffer,includeStats && stats ? bar : nil)) return true;
    }
    if (!context) context=[CIContext contextWithOptions:@{kCIContextCacheIntermediates:@NO}];
    if (!context) return false;
    CIImage* raw=shared ? [CIImage imageWithCVPixelBuffer:shared options:@{kCIImageColorSpace:NSNull.null}] : [CIImage imageWithBitmapData:data bytesPerRow:w*4 size:CGSizeMake(w,h)
                                      format:kCIFormatRGBA8 colorSpace:nil];
    CIImage* lcd=[(shared ? raw : [raw imageByApplyingOrientation:kCGImagePropertyOrientationDownMirrored]) imageBySettingAlphaOneInExtent:raw.extent];
    // Preserve 5:3 and 4:3. Crop out the lower LCD's two 40-pixel gutters.
    CIImage* main=Position(lcd,CGRectMake(0,h/2,w,h/2),60,0,1800.0/w);
    CIImage* touch=Position(lcd,CGRectMake(40*factor,0,320*factor,h/2),0,0,1.25/factor);
    CIImage* rounded=[touch imageByApplyingFilter:@"CIBlendWithAlphaMask"
        withInputParameters:@{kCIInputMaskImageKey:[CIImage imageWithCGImage:mask.CGImage],kCIInputBackgroundImageKey:
            [CIImage imageWithColor:[CIColor colorWithRed:0 green:0 blue:0 alpha:0]]}];
    CGFloat x=insetLeft?32:1488;
    CIImage* result=[main imageByCompositingOverImage:[CIImage imageWithColor:
        [CIColor colorWithRed:.035 green:.047 blue:.065]]];
    result=[[[CIImage imageWithCGImage:border.CGImage] imageByApplyingTransform:CGAffineTransformMakeTranslation(x-32,0)]
        imageByCompositingOverImage:result];
    result=[[rounded imageByApplyingTransform:CGAffineTransformMakeTranslation(x,32)]
        imageByCompositingOverImage:result];
    if (includeStats && stats) {
        result=[[[CIImage imageWithCGImage:bar.CGImage] imageByApplyingTransform:CGAffineTransformMakeTranslation(88,998)]
            imageByCompositingOverImage:result];
    }
    if (!result) return false;
    MovieScope renderTime{render};
    [context render:result toCVPixelBuffer:buffer bounds:CGRectMake(0,0,1920,1080) colorSpace:nil];
    return true;
}

}

void UpdatePerformance(double gameFPS, double speed, int clock) {
    const auto id=Cara::Recording::session.load();
    if (!id || !includeStats || Finishing() || !(gameFPS>=0)) return;
    dispatch_async(Cara::Recording::queue, ^{
        if (id==Cara::Recording::session.load())
            stats=[NSString stringWithFormat:@"%.0f FPS    %.0f%% Speed    %d%% CLK",gameFPS,speed,clock];
    });
}

bool Recording() { return Cara::Recording::Active() && !finishing.load(); }
bool Finishing() { return finishing.load(); }

NSString* StartRecording() {
    if (Finishing() || Recording()) return @"A recording is already in progress.";
    NSFileManager* files = NSFileManager.defaultManager;
    NSURL* base = [files URLsForDirectory:NSDocumentDirectory inDomains:NSUserDomainMask].firstObject;
    NSURL* folder = [base URLByAppendingPathComponent:@"Recordings" isDirectory:YES];
    NSError* error = nil;
    if (!folder || ![files createDirectoryAtURL:folder withIntermediateDirectories:YES
                                     attributes:nil error:&error])
        return error.localizedDescription ?: @"Cannot create the Recordings folder.";
    NSDateFormatter* date = [NSDateFormatter new];
    date.locale = [NSLocale localeWithLocaleIdentifier:@"en_US_POSIX"];
    date.dateFormat = @"yyyy-MM-dd HH.mm.ss";
    NSString* name = [NSString stringWithFormat:@"Cara %@ %@.mp4", [date stringFromDate:NSDate.date],
                      [NSUUID.UUID.UUIDString substringToIndex:8]];
    NSUserDefaults* prefs=NSUserDefaults.standardUserDefaults;
    widescreen=![prefs boolForKey:@"movieStacked"];
    limitCapture=widescreen && [prefs boolForKey:@"movieLimit30"];
    insetLeft=[prefs boolForKey:@"movieInsetLeft"];
    includeStats=widescreen && [prefs boolForKey:@"movieShowFPS"];
    if (useGPU && widescreen) {
        // The writer can encode frame one with Core Image while Metal builds.
        // Keep an in-flight build alive if the user stops immediately.
        auto job=std::make_shared<MovieCompositor>();
        compositor=job;
        dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED,0), ^{
            @autoreleasepool {
                const auto start=Time::now();
                bool ok=job->Prepare();
                job->buildNs.store(std::chrono::duration_cast<std::chrono::nanoseconds>(
                    Time::now()-start).count());
                job->ready.store(ok,std::memory_order_release);
            }
        });
    }
    Cara::Recording::Start([folder URLByAppendingPathComponent:name]);
    return nil;
}

// Start and stop on the main thread. Drain the encoder away from UIKit and the GL thread.
NSURL* LatestMovie() {
    NSString* name=[NSUserDefaults.standardUserDefaults stringForKey:@"latestGameplayMP4"];
    if (![name isEqual:name.lastPathComponent] || ![name hasPrefix:@"Cara "] || ![name.pathExtension isEqual:@"mp4"]) return nil;
    NSURL* documents=[NSFileManager.defaultManager URLsForDirectory:NSDocumentDirectory inDomains:NSUserDomainMask].firstObject;
    NSURL* url=[[documents URLByAppendingPathComponent:@"Recordings"] URLByAppendingPathComponent:name];
    return [url checkResourceIsReachableAndReturnError:nil]?url:nil;
}

void Finish(void (^completion)(NSString*, NSURL*)) {
    if (!Cara::Recording::Active() || finishing.exchange(true)) return;
    NSURL* output=Cara::Recording::destination; // FinishMovie clears the shared writer state.
    UIApplication* app = UIApplication.sharedApplication;
    __block UIBackgroundTaskIdentifier task = UIBackgroundTaskInvalid;
    void (^endTask)() = ^{
        if (task != UIBackgroundTaskInvalid) {
            [app endBackgroundTask:task];
            task = UIBackgroundTaskInvalid;
        }
    };
    task = [app beginBackgroundTaskWithName:@"Save gameplay" expirationHandler:endTask];
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
        @autoreleasepool {
            const auto finishStart=Time::now();
            NSString* error = Cara::Recording::FinishMovie();
            if (previousOutput) { CVPixelBufferRelease(previousOutput); previousOutput=nullptr; }
            const uint64_t buildNs=compositor ? compositor->buildNs.load() : 0;
            compositor.reset();
            previousBar=nil;
            previousLCD=nil;
            if (profileMovie) {
                finalize.add(finishStart);
                NSDictionary* times=@{@"prepare":@[@1,@(buildNs),@(buildNs)], @"gpu":gpuPass.report(), @"gpuWait":gpuWait.report(), @"compare":compareLCD.report(), @"repeat":reusedFrame.report(), @"capture":capture.report(), @"retire":retire.report(),
                    @"backlog":backlog.report(), @"setup":setup.report(), @"compose":compose.report(), @"render":render.report(),
                    @"writer":writerTail.report(), @"finalize":finalize.report()};
                NSURL* docs=[NSFileManager.defaultManager URLsForDirectory:NSDocumentDirectory inDomains:NSUserDomainMask].firstObject;
                [[NSJSONSerialization dataWithJSONObject:times options:0 error:nil]
                    writeToURL:[docs URLByAppendingPathComponent:@"cara/movie-profile.json"] atomically:YES];
            }
            dispatch_async(dispatch_get_main_queue(), ^{
                context=nil; mask=nil; border=nil; bar=nil; stats=nil; drawnStats=nil;
                finishing.store(false);
                endTask();
                if (!error) [NSUserDefaults.standardUserDefaults setObject:output.lastPathComponent forKey:@"latestGameplayMP4"];
                completion(error,error?nil:output);
            });
        }
    });
}

static void ReadPixels(NSMutableData* data,int y,int w,int h) {
    GLint buffer, read, alignment, length, rows, columns;
    glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &buffer);
    glGetIntegerv(GL_READ_BUFFER, &read);
    glGetIntegerv(GL_PACK_ALIGNMENT, &alignment);
    glGetIntegerv(GL_PACK_ROW_LENGTH, &length);
    glGetIntegerv(GL_PACK_SKIP_ROWS, &rows);
    glGetIntegerv(GL_PACK_SKIP_PIXELS, &columns);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    glReadBuffer(GL_COLOR_ATTACHMENT0);
    glPixelStorei(GL_PACK_ALIGNMENT, 4);
    glPixelStorei(GL_PACK_ROW_LENGTH, 0);
    glPixelStorei(GL_PACK_SKIP_ROWS, 0);
    glPixelStorei(GL_PACK_SKIP_PIXELS, 0);
    glReadPixels(0, y, w, h, GL_RGBA, GL_UNSIGNED_BYTE, data.mutableBytes);
    glPixelStorei(GL_PACK_SKIP_PIXELS, columns);
    glPixelStorei(GL_PACK_SKIP_ROWS, rows);
    glPixelStorei(GL_PACK_ROW_LENGTH, length);
    glPixelStorei(GL_PACK_ALIGNMENT, alignment);
    glReadBuffer(read);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, buffer);
}

// Reports use the stacked LCDs. Save previews retain the original top-only
// dimensions. Both exclude controls, menus and the system status bar.
static NSData* ScreenJPEG(unsigned factor, bool both) {
    if (!factor || factor>4) return nil;
    const int w=400*factor,h=(both?480:240)*factor;
    NSMutableData* rgba=[NSMutableData dataWithLength:size_t(w)*h*4];
    if (!rgba) return nil;
    ReadPixels(rgba,both?0:h,w,h);
    if (glGetError()!=GL_NO_ERROR) return nil;
    CGDataProviderRef provider=CGDataProviderCreateWithCFData((__bridge CFDataRef)rgba);
    if (!provider) return nil;
    CGColorSpaceRef space=CGColorSpaceCreateDeviceRGB();
    CGImageRef source=CGImageCreate(w,h,8,32,w*4,space,kCGImageAlphaNoneSkipLast,
                                     provider,nullptr,false,kCGRenderingIntentDefault);
    CGColorSpaceRelease(space);
    CGDataProviderRelease(provider);
    if (!source) return nil;
    UIImage* image=[UIImage imageWithCGImage:source scale:1 orientation:UIImageOrientationDownMirrored];
    CGImageRelease(source);
    UIGraphicsImageRendererFormat* format=[UIGraphicsImageRendererFormat defaultFormat];
    format.scale=1;
    format.opaque=YES;
    const CGFloat scale=both?std::min(1.0,1200.0/h):1.0;
    CGSize size=both?CGSizeMake(w*scale,h*scale):CGSizeMake(300,180);
    UIGraphicsImageRenderer* renderer=[[UIGraphicsImageRenderer alloc] initWithSize:size format:format];
    return [renderer JPEGDataWithCompressionQuality:0.83 actions:^(UIGraphicsImageRendererContext*) {
        [image drawInRect:CGRectMake(0,0,size.width,size.height)];
    }];
}

NSData* TopScreenJPEG(unsigned factor) { return ScreenJPEG(factor,false); }
NSData* ReportJPEG(unsigned factor) { return ScreenJPEG(factor,true); }

// The presentation thread owns the GL names. A slot remains reserved until
// Core Image finishes sampling its pixel buffer on the serial encoder queue.
namespace {
using namespace Cara::Recording;
struct Surface {
    dispatch_semaphore_t freeSlot{};
    CVPixelBufferRef pixels{};
    CVOpenGLESTextureRef texture{};
    GLuint fbo{};
    GLsync fence{};
    Clock::time_point stamp{};
    unsigned long token{};
};
struct Pool {
    CVOpenGLESTextureCacheRef cache{};
    // A cold encoder can take four presentation intervals to begin writing.
    // Bound the ring to 3.7 MiB at 1x, and 8.8 MiB at 2x.
    Surface slots[5]{};
    unsigned capacity{};
    unsigned write{},read{},waiting{};
    int w{},h{};
    bool disabled{};
};
thread_local Pool pool;

void Retire(bool drain) {
    while (pool.waiting) {
        auto& slot=pool.slots[pool.read];
        MovieScope poll{retire};
        const auto status=glClientWaitSync(slot.fence,drain?GL_SYNC_FLUSH_COMMANDS_BIT:0,drain?1000000000ULL:0);
        if (!drain && status==GL_TIMEOUT_EXPIRED) break;
        glDeleteSync(slot.fence);
        slot.fence=nullptr;
        const auto stamp=slot.stamp;
        const auto token=slot.token;
        const int w=pool.w,h=pool.h;
        CVPixelBufferRef src=CVPixelBufferRetain(slot.pixels);
        dispatch_semaphore_t gate=slot.freeSlot;
        const auto enqueued=profileMovie ? Time::now() : Time::time_point{};
        dispatch_async(queue, ^{
            @autoreleasepool {
                if (session.load()==token) {
                    if (status==GL_WAIT_FAILED || status==GL_TIMEOUT_EXPIRED) failure=@"Screen capture timed out.";
                    else {
                        if (profileMovie) backlog.add(enqueued);
                        const bool repeat=reuseLCD && SameLCD(src,w,h);
                        const auto begin=profileMovie ? Time::now() : Time::time_point{};
                        if (!repeat && previousOutput) {
                            CVPixelBufferRelease(previousOutput);
                            previousOutput=nullptr;
                        }
                        __block auto tail=begin;
                        Picture(nil,w,h,stamp,^bool(NSData*,int,int,CVPixelBufferRef out) {
                            if (profileMovie) setup.add(begin);
                            const bool ok=Compose(nil,w,h,out,src);
                            if (ok && reuseLCD && previousLCD) previousOutput=CVPixelBufferRetain(out);
                            if (profileMovie) tail=Time::now();
                            return ok;
                        },repeat ? previousOutput : nullptr);
                        if (profileMovie && repeat) reusedFrame.add(begin);
                        if (profileMovie && tail!=begin) writerTail.add(tail);
                    }
                }
                CVPixelBufferRelease(src);
                dispatch_semaphore_signal(gate);
            }
        });
        pool.read=(pool.read+1)%pool.capacity;
        --pool.waiting;
    }
}
}
void DrainReadback() {
    if (!pool.cache && !pool.disabled) return;
    Retire(true);
    for (auto& slot:pool.slots) {
        if (slot.fbo) glDeleteFramebuffers(1,&slot.fbo);
        if (slot.texture) CFRelease(slot.texture);
        if (slot.pixels) CVPixelBufferRelease(slot.pixels);
    }
    if (pool.cache) CFRelease(pool.cache);
    pool={};
}

static bool Allocate(int w,int h) {
    auto gl=EAGLContext.currentContext;
    if (!gl || CVOpenGLESTextureCacheCreate(nullptr,nullptr,gl,nullptr,&pool.cache)) return false;
    NSDictionary* attrs=@{(id)kCVPixelBufferIOSurfacePropertiesKey:@{},
                          (id)kCVPixelBufferOpenGLESCompatibilityKey:@YES};
    if (useGPU) {
        NSMutableDictionary* metalAttrs=[attrs mutableCopy];
        metalAttrs[(id)kCVPixelBufferMetalCompatibilityKey]=@YES;
        attrs=metalAttrs;
    }
    pool.w=w; pool.h=h;
    pool.capacity=w==400 ? 5 : 3;
    for (unsigned i=0;i<pool.capacity;++i) {
        auto& slot=pool.slots[i];
        slot.freeSlot=dispatch_semaphore_create(1);
        if (CVPixelBufferCreate(nullptr,w,h,kCVPixelFormatType_32BGRA,
                                (__bridge CFDictionaryRef)attrs,&slot.pixels)) return false;
        if (CVOpenGLESTextureCacheCreateTextureFromImage(nullptr,pool.cache,slot.pixels,nullptr,
            GL_TEXTURE_2D,GL_RGBA,w,h,GL_BGRA,GL_UNSIGNED_BYTE,0,&slot.texture)) return false;
        glGenFramebuffers(1,&slot.fbo);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER,slot.fbo);
        glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,
                               CVOpenGLESTextureGetName(slot.texture),0);
        if (glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE) return false;
    }
    return true;
}

static bool CopyLCDs(int w,int h,unsigned long token,Clock::time_point now) {
    if (pool.disabled) return false;
    GLint draw=0;
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&draw);
    if (!pool.cache) {
        GLint texture=0;
        glGetIntegerv(GL_TEXTURE_BINDING_2D,&texture);
        bool ok=Allocate(w,h);
        glBindTexture(GL_TEXTURE_2D,texture);
        if (!ok) {
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER,draw);
            DrainReadback();
            pool.disabled=true;
            return false;
        }
    }
    auto& slot=pool.slots[pool.write];
    // Never block gameplay behind a slow writer. A busy slot belongs to an
    // earlier frame until the GPU fence and serial composition have both finished.
    if (dispatch_semaphore_wait(slot.freeSlot,DISPATCH_TIME_NOW)) return true;
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER,slot.fbo);
    const bool scissor=glIsEnabled(GL_SCISSOR_TEST);
    if (scissor) glDisable(GL_SCISSOR_TEST);
    glBlitFramebuffer(0,0,w,h,0,h,w,0,GL_COLOR_BUFFER_BIT,GL_NEAREST);
    if (scissor) glEnable(GL_SCISSOR_TEST);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER,draw);
    slot.fence=glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE,0);
    if (!slot.fence) {
        dispatch_semaphore_signal(slot.freeSlot);
        DrainReadback();
        pool.disabled=true;
        return false;
    }
    slot.stamp=now; slot.token=token;
    ++pool.waiting; pool.write=(pool.write+1)%pool.capacity;
    return true;
}
// The caller binds the stacked LCD framebuffer after LCD scaling and before skin overlays.
void ReadLCDs(int w, int h) {
    using namespace Cara::Recording;
    MovieScope sample{capture};
    const auto token = session.load();
    if (!token || finishing.load()) return;
    // Only the GLES presentation thread advances this clock. Always take frame one.
    // Skip readback entirely between movie samples. Do not slow guest presentation.
    static thread_local unsigned long lastToken=0;
    static thread_local Clock::time_point due;
    const auto now=Clock::now();
    if (pool.cache && (pool.w!=w || pool.h!=h || !widescreen)) DrainReadback();
    Retire(false);
    if (limitCapture && lastToken==token && now<due) return;
    const bool first=lastToken!=token;
    if (limitCapture) {
        constexpr auto step=std::chrono::nanoseconds(1000000000/30);
        if (lastToken!=token || now-due>=step) due=now;
        due+=step;
    }
    lastToken=token;
    @autoreleasepool {
        if (widescreen && w<=1600 && CopyLCDs(w,h,token,now)) {
            // Submit frame one even if no second presentation follows.
            if (first) Retire(true);
            return;
        }
        if (dispatch_semaphore_wait(pictures, DISPATCH_TIME_NOW)) return;
        NSMutableData* data = [NSMutableData dataWithLength:size_t(w)*h*4];
        if (!data) {
            dispatch_semaphore_signal(pictures);
            return;
        }
        ReadPixels(data,0,w,h);
        dispatch_async(queue, ^{
            @autoreleasepool {
                if (session.load() == token) {
                    if (widescreen) Picture(data,w,h,now,^bool(NSData* d,int a,int b,CVPixelBufferRef out){
                        return Compose(d,a,b,out,nullptr);
                    });
                    else Picture(data,w,h,now);
                }
            }
            dispatch_semaphore_signal(pictures);
        });
    }
}
}
