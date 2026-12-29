// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#import "ios/artwork_store.h"

static CaraArtworkStore* MacArtworkStore() {
    static CaraArtworkStore* store;
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        NSString* path=NSProcessInfo.processInfo.environment[@"CARA_USER_DIR"];
        if (!path.length) path=[NSHomeDirectory() stringByAppendingPathComponent:@"Library/Application Support/Cara"];
        store=[[CaraArtworkStore alloc] initWithRoot:[NSURL fileURLWithPath:[path stringByAppendingPathComponent:@"Artwork"]]];
    });
    return store;
}

// Main queue only. A replaced request must never publish a stale cover.
static NSMutableDictionary* MacCoverRequests() {
    static NSMutableDictionary* pending=[NSMutableDictionary new];
    return pending;
}
static NSCache* MacCovers() {
    static NSCache* cache=[NSCache new];
    cache.totalCostLimit=64*1024*1024;
    return cache;
}
static void CaraMacCover(NSURL* game, void(^completion)(NSImage*)) {
    NSImage* cached=[MacCovers() objectForKey:game];
    if (cached) { completion(cached); return; }
    NSMutableArray* callbacks=MacCoverRequests()[game];
    if (callbacks) { [callbacks addObject:[completion copy]]; return; }
    callbacks=[NSMutableArray arrayWithObject:[completion copy]];
    MacCoverRequests()[game]=callbacks;
    static dispatch_queue_t catalog=dispatch_queue_create("org.cara.catalog",DISPATCH_QUEUE_SERIAL);
    void (^publish)(NSImage*)=^(NSImage* image) {
        dispatch_async(dispatch_get_main_queue(), ^{
            if (MacCoverRequests()[game]!=callbacks) return;
            [MacCoverRequests() removeObjectForKey:game];
            if (image) [MacCovers() setObject:image forKey:game cost:(NSUInteger)(image.size.width*image.size.height*4)];
            for (void (^callback)(NSImage*) in callbacks) callback(image);
        });
    };
    static dispatch_queue_t disk=dispatch_queue_create("org.cara.covers",DISPATCH_QUEUE_SERIAL);
    dispatch_async(disk, ^{
        NSDictionary* local=[MacArtworkStore() localArtworkForURL:game];
        if (local[@"cover"]) { publish(local[@"cover"]); return; }
        dispatch_async(catalog, ^{
            publish([MacArtworkStore() artworkForURL:game title:game.lastPathComponent.stringByDeletingPathExtension local:local][@"cover"]);
        });
    });
}
static BOOL CaraMacCustomCover(NSURL* game, NSURL* image, NSError** error) {
    if (!image) [MacArtworkStore() removeOverridesForGame:game];
    else if (![MacArtworkStore() importImage:image forGame:game hero:NO error:error]) return NO;
    [MacCovers() removeObjectForKey:game];
    NSArray* pending=MacCoverRequests()[game];
    [MacCoverRequests() removeObjectForKey:game];
    for (void (^callback)(NSImage*) in pending) CaraMacCover(game,callback);
    return YES;
}
