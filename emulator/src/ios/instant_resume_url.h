// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#import "ios/suspend_checkpoint.h"

static NSString* const CaraFreshStartSelection = @"fresh-start";
inline NSURL* CaraInstantResumeURL(NSURL* suspend, NSString* title, bool new3DS, unsigned backend) {
    if (!suspend || !title.length) return nil;
    NSString* format = Core::StateFormat::Portable(backend) ? @"apple-v2" :
        (backend == 1 ? @"dyncom" : @"fastinterp");
    NSString* key = [NSString stringWithFormat:@"%@-%@-%@-%@", title,
        suspend.lastPathComponent.stringByDeletingPathExtension, new3DS ? @"new" : @"old", format];
    NSURL* root = [suspend.URLByDeletingLastPathComponent.URLByDeletingLastPathComponent
        URLByAppendingPathComponent:@"Resume" isDirectory:YES];
    return [root URLByAppendingPathComponent:key isDirectory:YES];
}

inline NSDate* CaraInstantResumeDate(NSURL* suspend, NSString* title, NSData* hash, NSString* engine,
                                     bool new3DS, unsigned backend) {
    NSURL* dir = CaraInstantResumeURL(suspend, title, new3DS, backend);
    for (NSString* name in @[@"latest", @"previous"]) {
        NSDate* date = CaraCompatibleSuspendCheckpoint([dir URLByAppendingPathComponent:name],
                                                        hash, engine, new3DS, backend);
        if (date) return date;
    }
    return nil;
}
