#define GLES_SILENCE_DEPRECATION
#import <OpenGLES/ES3/gl.h>
#import <UIKit/UIKit.h>
#include "game_movie.h"
#include "cara/apple_movie.inl"

namespace Cara::Movie {
namespace {
std::atomic<bool> finishing{};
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
            NSString* error = Cara::Recording::FinishMovie();
            dispatch_async(dispatch_get_main_queue(), ^{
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

// The caller binds the stacked LCD framebuffer before presentation scaling or skin overlays.
void ReadLCDs(int w, int h) {
    using namespace Cara::Recording;
    const auto token = session.load();
    if (!token || finishing.load() || dispatch_semaphore_wait(pictures, DISPATCH_TIME_NOW)) return;
    @autoreleasepool {
        const auto now = Clock::now();
        NSMutableData* data = [NSMutableData dataWithLength:size_t(w)*h*4];
        if (!data) {
            dispatch_semaphore_signal(pictures);
            return;
        }
        ReadPixels(data,0,w,h);
        dispatch_async(queue, ^{
            @autoreleasepool {
                if (session.load() == token) Picture(data, w, h, now);
            }
            dispatch_semaphore_signal(pictures);
        });
    }
}
}
