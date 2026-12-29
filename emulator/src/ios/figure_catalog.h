// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#import <Foundation/Foundation.h>

static NSDictionary* CaraReadCatalog(NSData* data) {
    if (!data.length || data.length>2*1024*1024) return nil;
    id top=[NSJSONSerialization JSONObjectWithData:data options:0 error:nil];
    if (![top isKindOfClass:NSDictionary.class]) return nil;
    NSArray* list=top[@"amiibo"];
    if (![list isKindOfClass:NSArray.class] || list.count<900 || list.count>5000) return nil;
    NSMutableDictionary* result=[NSMutableDictionary dictionary];
    NSCharacterSet* invalid=[NSCharacterSet characterSetWithCharactersInString:@"0123456789abcdefABCDEF"].invertedSet;
    for (NSDictionary* row in list) {
        if (![row isKindOfClass:NSDictionary.class]) return nil;
        for (NSString* field in @[@"head",@"tail",@"name",@"amiiboSeries",@"type"]) {
            NSString* text=row[field];
            if (![text isKindOfClass:NSString.class] || !text.length || text.length>128 ||
                [text rangeOfCharacterFromSet:NSCharacterSet.controlCharacterSet].location!=NSNotFound) return nil;
        }
        NSString* head=row[@"head"], *tail=row[@"tail"];
        NSString* key=[[head stringByAppendingString:tail] lowercaseString];
        if (head.length!=8 || tail.length!=8 || [key rangeOfCharacterFromSet:invalid].location!=NSNotFound || result[key]) return nil;
        result[key]=@[row[@"name"],row[@"amiiboSeries"],row[@"type"]];
    }
    return [result copy];
}

static NSURL* CaraLiveCatalogURL() {
    NSURL* caches=[NSFileManager.defaultManager URLsForDirectory:NSCachesDirectory inDomains:NSUserDomainMask].firstObject;
    return [caches URLByAppendingPathComponent:@"cara-figures-v1.json"];
}

// Main queue only. Fetch the same catalog for everyone, never the tag UID.
// Updates supplement bundled records. Reject partial and malformed responses.
static void CaraRefreshCatalog(NSString* key,void (^apply)(NSArray*)) {
    static NSDictionary* cached;
    static NSDate* checked;
    static BOOL loading;
    static NSMutableArray* listeners;
    NSURL* path=CaraLiveCatalogURL();
    if (!cached) {
        cached=CaraReadCatalog([NSData dataWithContentsOfURL:path])?:@{};
        if (cached.count) { NSDate* date = nil; [path getResourceValue:&date forKey:NSURLContentModificationDateKey error:nil]; checked = date; }
    }
    if (cached[key]) apply(cached[key]);
    if (checked && checked.timeIntervalSinceNow<=0 && checked.timeIntervalSinceNow>-86400) return;
    if (!listeners) listeners=[NSMutableArray array];
    [listeners addObject:[^(NSDictionary* rows){ if (rows[key]) apply(rows[key]); } copy]];
    if (loading) return;
    loading=YES;
    NSMutableURLRequest* request=[NSMutableURLRequest requestWithURL:[NSURL URLWithString:@"https://amiiboapi.org/api/amiibo/"]];
    request.timeoutInterval=10;
    request.HTTPShouldHandleCookies=NO;
    [[NSURLSession.sharedSession dataTaskWithRequest:request completionHandler:^(NSData* data,NSURLResponse* response,NSError* error){
        NSDictionary* fresh=(!error && [response isKindOfClass:NSHTTPURLResponse.class] &&
            ((NSHTTPURLResponse*)response).statusCode==200)?CaraReadCatalog(data):nil;
        dispatch_async(dispatch_get_main_queue(), ^{
            loading=NO;
            NSArray* waiting=[listeners copy];
            [listeners removeAllObjects];
            if (fresh.count<MAX(930u,cached.count)) return;
            cached=fresh;
            checked=[NSDate date];
            dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY,0), ^{
                [data writeToURL:path options:NSDataWritingAtomic error:nil];
            });
            for (void (^notify)(NSDictionary*) in waiting) notify(fresh);
        });
    }] resume];
}
