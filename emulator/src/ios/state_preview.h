// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#import <Foundation/Foundation.h>

// Store an optional device-local preview outside the portable state and sync
// directories. A replaced or restored slot must never show a previous image.
inline NSData* CaraPreviewHeader(NSURL* state) {
    NSFileHandle* file=[NSFileHandle fileHandleForReadingFromURL:state error:nil];
    NSData* data=nil;
    @try { data=[file readDataOfLength:256]; }
    @catch (NSException*) { return nil; }
    @finally { [file closeFile]; }
    return data.length==256 ? data : nil;
}
inline NSURL* CaraPreviewURL(NSURL* state) {
    NSURL* base=[NSFileManager.defaultManager URLsForDirectory:NSCachesDirectory inDomains:NSUserDomainMask].firstObject;
    NSURL* folder=[base URLByAppendingPathComponent:@"Cara/StatePreviews" isDirectory:YES];
    if ([@[@"latest",@"previous",@"before-load"] containsObject:state.lastPathComponent] ||
        [state.lastPathComponent hasPrefix:@"latest.recovery-"] ||
        [state.lastPathComponent hasPrefix:@"previous.recovery-"])
        folder=[folder URLByAppendingPathComponent:state.URLByDeletingLastPathComponent.lastPathComponent isDirectory:YES];
    return [folder URLByAppendingPathComponent:state.lastPathComponent];
}
inline BOOL CaraWritePreview(NSURL* state, NSURL* target, NSData* jpeg) {
    NSData* header=CaraPreviewHeader(state);
    if (!header || !jpeg.length || jpeg.length>256*1024 || !target) return NO;
    if (![NSFileManager.defaultManager createDirectoryAtURL:target.URLByDeletingLastPathComponent
        withIntermediateDirectories:YES attributes:nil error:nil]) return NO;
    NSMutableData* packet=[header mutableCopy];
    [packet appendData:jpeg];
    return [packet writeToURL:target options:NSDataWritingAtomic error:nil];
}
inline NSData* CaraReadPreview(NSURL* state, NSURL* target) {
    NSNumber* size=nil;
    if (![target getResourceValue:&size forKey:NSURLFileSizeKey error:nil] ||
        size.unsignedLongLongValue<=256 || size.unsignedLongLongValue>256+256*1024) return nil;
    NSData* packet=[NSData dataWithContentsOfURL:target];
    if (packet.length<=256 || ![[packet subdataWithRange:NSMakeRange(0,256)] isEqual:CaraPreviewHeader(state)])
        return nil;
    return [packet subdataWithRange:NSMakeRange(256,packet.length-256)];
}
