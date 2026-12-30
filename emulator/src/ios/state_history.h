// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#import "ios/instant_resume_url.h"
#import "ios/state_preview.h"

// Build paths only from the running game's identity. Never take a path from
// the UI. A selection includes its header, so rotation while opening a game
// cannot silently change which snapshot will be restored.
inline NSDictionary<NSString*, NSURL*>* CaraHistoryFiles(NSURL* states, NSString* identity,
                                                          NSURL* resume, NSURL* suspend) {
    NSMutableDictionary* paths=[NSMutableDictionary new];
    if (!identity.length || ![identity.lastPathComponent isEqual:identity]) return paths;
    if (resume) {
        for (NSString* name in @[@"latest",@"previous",@"before-load",
                                @"latest.recovery-1",@"latest.recovery-2",
                                @"previous.recovery-1",@"previous.recovery-2"])
            paths[name]=[resume URLByAppendingPathComponent:name];
    }
    if (suspend) paths[@"suspend"]=suspend;
    for (unsigned i=1;i<=10;++i) {
        for (NSString* suffix in @[@"previous",@"v1-backup"]) {
            NSString* key=[NSString stringWithFormat:@"%02u.%@",i,suffix];
            NSString* filename=[NSString stringWithFormat:@"%@.%02u.carastate.%@",identity,i,suffix];
            paths[key]=[states URLByAppendingPathComponent:filename];
        }
    }
    return paths;
}
inline NSString* CaraHistoryTitle(NSString* key) {
    if ([key isEqual:@"latest"]) return @"Instant Resume";
    if ([key isEqual:@"previous"]) return @"Previous Instant Resume";
    if ([key isEqual:@"before-load"]) return @"Undo last load";
    if ([key isEqual:@"suspend"]) return @"Suspended game";
    if ([key containsString:@".recovery-"]) return @"Interrupted resume · manual recovery";
    return [NSString stringWithFormat:@"Slot %ld · %@",(long)key.integerValue,
        [key hasSuffix:@"v1-backup"]?@"Legacy backup":@"Previous version"];
}
inline NSString* CaraHistorySelection(NSString* key, NSData* header) {
    if (header.length!=256) return nil;
    return [NSString stringWithFormat:@"history:%@:%@",key,[header base64EncodedStringWithOptions:0]];
}
inline NSURL* CaraHistoryResolve(NSString* selection, NSDictionary<NSString*,NSURL*>* paths) {
    NSArray* parts=[selection componentsSeparatedByString:@":"];
    if (parts.count!=3 || ![parts[0] isEqual:@"history"]) return nil;
    NSURL* file=paths[parts[1]];
    if (!file) return nil;
    NSDictionary* attributes=[file resourceValuesForKeys:@[NSURLIsRegularFileKey,NSURLIsSymbolicLinkKey] error:nil];
    if (![attributes[NSURLIsRegularFileKey] boolValue] || [attributes[NSURLIsSymbolicLinkKey] boolValue]) return nil;
    return [selection isEqual:CaraHistorySelection(parts[1],CaraPreviewHeader(file))]?file:nil;
}

// The core rotates the state first. Move a cached thumbnail only when its
// embedded header agrees with the newly published backup.
inline void CaraRotatePreview(NSURL* source, NSURL* backup) {
    if (!source || !backup) return;
    NSData* jpeg=CaraReadPreview(backup,CaraPreviewURL(source));
    if (jpeg) CaraWritePreview(backup,CaraPreviewURL(backup),jpeg);
}
inline void CaraPublishResumePreview(NSURL* directory, NSData* jpeg) {
    if (!directory) return;
    NSURL* latest=[directory URLByAppendingPathComponent:@"latest"];
    CaraRotatePreview(latest,[directory URLByAppendingPathComponent:@"previous"]);
    if (jpeg) CaraWritePreview(latest,CaraPreviewURL(latest),jpeg);
}
