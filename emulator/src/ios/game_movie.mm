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
void Finish(void (^completion)(NSString*)) {
    if (!Cara::Recording::Active() || finishing.exchange(true)) return;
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
                completion(error);
            });
        }
    });
}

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
        glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, data.mutableBytes);
        glPixelStorei(GL_PACK_SKIP_PIXELS, columns);
        glPixelStorei(GL_PACK_SKIP_ROWS, rows);
        glPixelStorei(GL_PACK_ROW_LENGTH, length);
        glPixelStorei(GL_PACK_ALIGNMENT, alignment);
        glReadBuffer(read);
        glBindBuffer(GL_PIXEL_PACK_BUFFER, buffer);
        dispatch_async(queue, ^{
            @autoreleasepool {
                if (session.load() == token) Picture(data, w, h, now);
            }
            dispatch_semaphore_signal(pictures);
        });
    }
}
}
