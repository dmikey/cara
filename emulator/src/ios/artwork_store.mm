// SPDX-License-Identifier: GPL-2.0-or-later
#import "ios/artwork_store.h"
#import <ImageIO/ImageIO.h>
#import <CommonCrypto/CommonDigest.h>
#include <cmath>

#if TARGET_OS_OSX
static NSImage* ArtworkFromCG(CGImageRef cg) { return [[NSImage alloc] initWithCGImage:cg size:NSZeroSize]; }
static NSData* ArtworkJPEG(NSImage* image,double quality) {
    CGImageRef cg=[image CGImageForProposedRect:nullptr context:nil hints:nil];
    if(!cg) return nil;
    return [[[NSBitmapImageRep alloc] initWithCGImage:cg] representationUsingType:NSBitmapImageFileTypeJPEG properties:@{NSImageCompressionFactor:@(quality)}];
}
#else
static UIImage* ArtworkFromCG(CGImageRef cg) { return [UIImage imageWithCGImage:cg]; }
#define ArtworkJPEG UIImageJPEGRepresentation
#endif

static const NSUInteger CaraArtworkMaxBytes=12*1024*1024;
static NSString* ArtworkKey(NSURL* game, BOOL legacy=NO) {
    NSData* data=[game.URLByStandardizingPath.absoluteString dataUsingEncoding:NSUTF8StringEncoding];
    // The app container UUID can change across installs. Use the relative
    // path only inside our own Documents directory, never the display name.
    NSString* prefix=[NSHomeDirectory().stringByStandardizingPath stringByAppendingString:@"/Documents/"];
    NSString* path=game.path.stringByStandardizingPath;
    if(!legacy && game.isFileURL && [path hasPrefix:prefix])
        data=[[@"documents:" stringByAppendingString:[path substringFromIndex:prefix.length]]
            dataUsingEncoding:NSUTF8StringEncoding];
    unsigned char digest[CC_SHA256_DIGEST_LENGTH]; CC_SHA256(data.bytes,(CC_LONG)data.length,digest);
    NSMutableString* key=[NSMutableString new]; for(unsigned char byte : digest) [key appendFormat:@"%02x",byte]; return key;
}
static NSError* ArtworkError(NSString* message) { return [NSError errorWithDomain:@"CaraArtwork" code:1 userInfo:@{NSLocalizedDescriptionKey:message}]; }
static NSString* ArtworkCategory(BOOL hero) { return hero?@"Named_Snaps":@"Named_Boxarts"; }
static NSURL* ArtworkCatalogURL(NSString* category) {
    return [NSURL URLWithString:[NSString stringWithFormat:@"https://thumbnails.libretro.com/Nintendo%%20-%%20Nintendo%%203DS/%@/",category]];
}
static NSString* const ArtworkRepository = @"libretro-thumbnails/Nintendo_-_Nintendo_3DS";
static NSURL* ArtworkRepositoryIndexURL() {
    return [NSURL URLWithString:[NSString stringWithFormat:
        @"https://api.github.com/repos/%@/git/trees/master?recursive=1", ArtworkRepository]];
}
static NSURL* ArtworkRepositoryImageURL(NSString* category, NSString* name) {
    NSURL* base = [NSURL URLWithString:[NSString stringWithFormat:
        @"https://raw.githubusercontent.com/%@/master/", ArtworkRepository]];
    return [[base URLByAppendingPathComponent:category isDirectory:YES] URLByAppendingPathComponent:name];
}
static BOOL ArtworkHostAllowed(NSURL* url) {
    if (![url.scheme isEqualToString:@"https"]) return NO;
    return [url.host isEqualToString:@"thumbnails.libretro.com"] ||
           [url.host isEqualToString:@"api.github.com"] ||
           [url.host isEqualToString:@"raw.githubusercontent.com"];
}
static BOOL ArtworkCatalogNameIsValid(NSString* name) {
    return [name isKindOfClass:NSString.class] && name.length && [name.lastPathComponent isEqual:name] &&
        [name.pathExtension.lowercaseString isEqual:@"png"] && ![name containsString:@".."] &&
        ![name containsString:@":"];
}
static CaraArtImage* ArtworkImage(NSData* data,NSUInteger maximum) {
    if(!data.length || data.length>CaraArtworkMaxBytes) return nil;
    CGImageSourceRef source=CGImageSourceCreateWithData((__bridge CFDataRef)data,nullptr); if(!source) return nil;
    NSDictionary* properties=CFBridgingRelease(CGImageSourceCopyPropertiesAtIndex(source,0,nullptr));
    double width=[properties[(__bridge NSString*)kCGImagePropertyPixelWidth] doubleValue];
    double height=[properties[(__bridge NSString*)kCGImagePropertyPixelHeight] doubleValue];
    if(width<=0 || height<=0 || width*height>100000000) { CFRelease(source); return nil; }
    NSDictionary* options=@{(__bridge NSString*)kCGImageSourceCreateThumbnailFromImageAlways:@YES,(__bridge NSString*)kCGImageSourceCreateThumbnailWithTransform:@YES,(__bridge NSString*)kCGImageSourceThumbnailMaxPixelSize:@(maximum),(__bridge NSString*)kCGImageSourceShouldCacheImmediately:@YES};
    CGImageRef cg=CGImageSourceCreateThumbnailAtIndex(source,0,(__bridge CFDictionaryRef)options); CFRelease(source);
    CaraArtImage* image=cg?ArtworkFromCG(cg):nil; if(cg) CGImageRelease(cg); return image;
}

// Libretro often stores 3DS captures as a 400x480 two-screen stack.
// Extract the upper 400x240 screen only for that layout; custom art is untouched.
static CaraArtImage* ArtworkHero(CaraArtImage* image) {
#if TARGET_OS_OSX
    return image;
#else
    if(!image.CGImage) return image;
    size_t width=CGImageGetWidth(image.CGImage),height=CGImageGetHeight(image.CGImage);
    double ratio=double(width)/height;
    if(ratio<.82 || ratio>.85) return image;
    CGImageRef top=CGImageCreateWithImageInRect(image.CGImage,CGRectMake(0,0,width,floor(width*.6)));
    CaraArtImage* result=top?ArtworkFromCG(top):image; if(top) CGImageRelease(top); return result;
#endif
}

@implementation CaraArtworkStore {
    NSURL* root;
    NSMutableDictionary* indexes;
    NSMutableDictionary* indexAttempts;
    NSMutableDictionary<NSString*,NSDate*>* attemptedGames;
    NSDictionary<NSString*, NSArray<NSString*>*>* repositoryIndex;
}
- (instancetype)initWithRoot:(NSURL*)url {
    if((self=[super init])) { root=url; indexes=[NSMutableDictionary new]; indexAttempts=[NSMutableDictionary new]; attemptedGames=[NSMutableDictionary new]; [NSFileManager.defaultManager createDirectoryAtURL:root withIntermediateDirectories:YES attributes:nil error:nil]; }
    NSURL* cache=[root URLByAppendingPathComponent:@"Cache"];
    [NSFileManager.defaultManager createDirectoryAtURL:cache withIntermediateDirectories:YES attributes:nil error:nil];
    [cache setResourceValue:@YES forKey:NSURLIsExcludedFromBackupKey error:nil];
    return self;
}
+ (NSString*)normalizedTitle:(NSString*)title {
    NSString* stem=title.stringByDeletingPathExtension;
    static NSRegularExpression* brackets;
    static dispatch_once_t once;
    dispatch_once(&once,^{ brackets=[NSRegularExpression regularExpressionWithPattern:@"\\([^)]*\\)|\\[[^]]*\\]" options:0 error:nil]; });
    stem=[brackets stringByReplacingMatchesInString:stem options:0 range:NSMakeRange(0,stem.length) withTemplate:@""];
    stem=[stem stringByFoldingWithOptions:NSDiacriticInsensitiveSearch|NSCaseInsensitiveSearch locale:[NSLocale localeWithLocaleIdentifier:@"en_US_POSIX"]];
    NSArray* words=[stem componentsSeparatedByCharactersInSet:NSCharacterSet.alphanumericCharacterSet.invertedSet];
    NSMutableArray* clean=[NSMutableArray new]; for(NSString* word in words) if(word.length && ![word isEqual:@"the"]) [clean addObject:word];
    return [clean componentsJoinedByString:@""];
}
+ (NSString*)matchName:(NSArray<NSString*>*)names game:(NSURL*)game title:(NSString*)title {
    NSString* filename=game.lastPathComponent.stringByDeletingPathExtension;
    for(NSString* name in names) if([name.stringByDeletingPathExtension isEqualToString:filename]) return name;
    for(NSString* candidate in @[filename,title?:@""]) {
        NSString* key=[self normalizedTitle:candidate]; if(!key.length) continue;
        NSMutableArray* matches=[NSMutableArray new];
        for(NSString* name in names) if([[self normalizedTitle:name] isEqual:key]) [matches addObject:name];
        // A region match is safe; ambiguous cross-region matches retain the embedded icon.
        for(NSString* region in @[@"(USA)",@"(Europe)",@"(Japan)"]) if([filename containsString:region]) {
            NSArray* same=[matches filteredArrayUsingPredicate:[NSPredicate predicateWithBlock:^BOOL(NSString* name,NSDictionary* bindings) { return [name containsString:region]; }]];
            if(same.count==1) return same.firstObject;
        }
        if(matches.count==1) return matches.firstObject;
    }
    return nil;
}
- (NSURL*)file:(NSString*)name game:(NSURL*)game custom:(BOOL)custom {
    NSURL* dir=[[root URLByAppendingPathComponent:custom?@"Custom":@"Cache"] URLByAppendingPathComponent:ArtworkKey(game)];
    [NSFileManager.defaultManager createDirectoryAtURL:dir withIntermediateDirectories:YES attributes:nil error:nil];
    NSURL* target=[dir URLByAppendingPathComponent:name];
    if(![NSFileManager.defaultManager fileExistsAtPath:target.path]) {
        NSString* old=ArtworkKey(game,YES);
        if(![dir.lastPathComponent isEqual:old]) {
            NSURL* legacy=[[dir.URLByDeletingLastPathComponent URLByAppendingPathComponent:old] URLByAppendingPathComponent:name];
            if([NSFileManager.defaultManager fileExistsAtPath:legacy.path] &&
               ![NSFileManager.defaultManager moveItemAtURL:legacy toURL:target error:nil] &&
               ![NSFileManager.defaultManager fileExistsAtPath:target.path]) return legacy;
        }
    }
    return target;
}
- (NSData*)download:(NSURL*)url {
    NSAssert(!NSThread.isMainThread,@"Artwork networking must stay off the main thread");
    if (!ArtworkHostAllowed(url)) return nil;
    dispatch_semaphore_t done=dispatch_semaphore_create(0); __block NSData* result=nil;
    NSURLSessionConfiguration* config=NSURLSessionConfiguration.ephemeralSessionConfiguration; config.timeoutIntervalForRequest=8; config.timeoutIntervalForResource=12;
    NSURLSession* session=[NSURLSession sessionWithConfiguration:config];
    NSURLSessionDownloadTask* task=[session downloadTaskWithURL:url completionHandler:^(NSURL* file,NSURLResponse* response,NSError* error) {
        NSNumber* size=nil; [file getResourceValue:&size forKey:NSURLFileSizeKey error:nil];
        if(!error && ArtworkHostAllowed(response.URL) &&
            [(NSHTTPURLResponse*)response statusCode]==200 &&
            size.unsignedLongLongValue<=CaraArtworkMaxBytes)
            result=[NSData dataWithContentsOfURL:file options:NSDataReadingMappedIfSafe error:nil];
        dispatch_semaphore_signal(done);
    }];
    [task resume]; BOOL timedOut=dispatch_semaphore_wait(done,dispatch_time(DISPATCH_TIME_NOW,13*NSEC_PER_SEC))!=0;
    if(timedOut) [task cancel]; [session finishTasksAndInvalidate]; return timedOut?nil:result;
}
- (NSArray<NSString*>*)repositoryNames:(NSString*)kind {
    if (!repositoryIndex) {
        NSData* bytes = [self download:ArtworkRepositoryIndexURL()];
        if (!bytes.length) return nil;
        id document = [NSJSONSerialization JSONObjectWithData:bytes options:0 error:nil];
        if (![document isKindOfClass:NSDictionary.class] ||
            ![document[@"tree"] isKindOfClass:NSArray.class] ||
            ![document[@"truncated"] isEqual:@NO]) return nil;
        NSMutableArray<NSString*>* covers = [NSMutableArray new];
        NSMutableArray<NSString*>* snapshots = [NSMutableArray new];
        for (id entry in document[@"tree"]) {
            if (![entry isKindOfClass:NSDictionary.class] || ![entry[@"type"] isEqual:@"blob"] ||
                ![entry[@"path"] isKindOfClass:NSString.class]) continue;
            NSArray<NSString*>* components = [entry[@"path"] componentsSeparatedByString:@"/"];
            if (components.count != 2 || !ArtworkCatalogNameIsValid(components[1])) continue;
            if ([components[0] isEqual:ArtworkCategory(NO)]) [covers addObject:components[1]];
            if ([components[0] isEqual:ArtworkCategory(YES)]) [snapshots addObject:components[1]];
        }
        repositoryIndex = @{ArtworkCategory(NO): covers, ArtworkCategory(YES): snapshots};
    }
    return repositoryIndex[kind];
}
- (NSArray*)index:(NSString*)kind {
    if([indexes[kind] count]) return indexes[kind];
    NSDate* attempt=indexAttempts[kind];
    if(attempt && -attempt.timeIntervalSinceNow<60) return @[];
    NSURL* path=[root URLByAppendingPathComponent:[kind stringByAppendingString:@".plist"]];
    NSDictionary* saved=[NSDictionary dictionaryWithContentsOfURL:path]; NSArray* names=[saved[@"names"] isKindOfClass:NSArray.class]?saved[@"names"]:nil;
    NSDate* date=[saved[@"date"] isKindOfClass:NSDate.class]?saved[@"date"]:NSDate.distantPast;
    if(-date.timeIntervalSinceNow<7*24*3600) { indexes[kind]=names?:@[]; return indexes[kind]; }
    indexAttempts[kind]=NSDate.date;
    NSURL* url=ArtworkCatalogURL(kind);
    NSString* html=[[NSString alloc] initWithData:[self download:url] encoding:NSUTF8StringEncoding];
    NSMutableArray* parsed=[NSMutableArray new];
    if(html.length) {
        NSRegularExpression* regex=[NSRegularExpression regularExpressionWithPattern:@"href=\"([^\"]+\\.png)\"" options:NSRegularExpressionCaseInsensitive error:nil];
        for(NSTextCheckingResult* match in [regex matchesInString:html options:0 range:NSMakeRange(0,html.length)]) {
            NSString* name=[[html substringWithRange:[match rangeAtIndex:1]] stringByRemovingPercentEncoding];
            if(ArtworkCatalogNameIsValid(name)) [parsed addObject:name];
        }
    }
    NSArray* available = parsed.count ? parsed : [self repositoryNames:kind];
    if (available.count) {
        names = available;
        [@{@"date":NSDate.date,@"names":names} writeToURL:path atomically:YES];
    }
    indexes[kind]=names?:@[]; return indexes[kind];
}
- (NSArray<NSString*>*)catalogNamesForHero:(BOOL)hero {
    NSString* category=ArtworkCategory(hero);
    // An explicit visit can retry an unavailable index from earlier in this session.
    if (indexes[category] && ![indexes[category] count]) {
        [indexes removeObjectForKey:category];
        [indexAttempts removeObjectForKey:category];
    }
    NSMutableOrderedSet<NSString*>* unique=[NSMutableOrderedSet new];
    for (NSString* name in [self index:category]) {
        if (ArtworkCatalogNameIsValid(name)) [unique addObject:name];
    }
    return [unique.array sortedArrayUsingSelector:@selector(localizedStandardCompare:)];
}
- (CaraArtImage*)catalogImageNamed:(NSString*)name hero:(BOOL)hero {
    NSString* category=ArtworkCategory(hero);
    if (!ArtworkCatalogNameIsValid(name) || ![[self index:category] containsObject:name]) return nil;
    NSData* bytes=[self download:[ArtworkCatalogURL(category) URLByAppendingPathComponent:name]];
    CaraArtImage* image=ArtworkImage(bytes,hero?1920:1024);
    if (!image) {
        bytes = [self download:ArtworkRepositoryImageURL(category, name)];
        image = ArtworkImage(bytes, hero ? 1920 : 1024);
    }
    return hero?ArtworkHero(image):image;
}
// Downloaded images are disposable; user overrides are never evicted.
- (void)trimCache {
    NSURL* cache=[root URLByAppendingPathComponent:@"Cache"];
    NSMutableArray* files=[NSMutableArray new]; unsigned long long total=0;
    for(NSURL* file in [NSFileManager.defaultManager enumeratorAtURL:cache includingPropertiesForKeys:@[NSURLFileSizeKey,NSURLContentModificationDateKey,NSURLIsRegularFileKey] options:NSDirectoryEnumerationSkipsHiddenFiles errorHandler:nil]) {
        NSDictionary* values=[file resourceValuesForKeys:@[NSURLFileSizeKey,NSURLContentModificationDateKey,NSURLIsRegularFileKey] error:nil];
        if([values[NSURLIsRegularFileKey] boolValue]) { total+=[values[NSURLFileSizeKey] unsignedLongLongValue]; [files addObject:@{@"url":file,@"size":values[NSURLFileSizeKey]?:@0,@"date":values[NSURLContentModificationDateKey]?:NSDate.distantPast}]; }
    }
    [files sortUsingComparator:^NSComparisonResult(NSDictionary* a,NSDictionary* b) { return [a[@"date"] compare:b[@"date"]]; }];
    for(NSDictionary* file in files) { if(total<=256ull*1024*1024) break; if([NSFileManager.defaultManager removeItemAtURL:file[@"url"] error:nil]) total-=[file[@"size"] unsignedLongLongValue]; }
}
- (NSDictionary*)localArtworkForURL:(NSURL*)game {
    NSMutableDictionary* result=[NSMutableDictionary new];
    for(NSString* kind in @[@"cover",@"hero"]) {
        NSString* file=[kind stringByAppendingString:@".jpg"];
        CaraArtImage* image=ArtworkImage([NSData dataWithContentsOfURL:[self file:file game:game custom:YES]], [kind isEqual:@"hero"]?1920:1024);
        if(!image) image=ArtworkImage([NSData dataWithContentsOfURL:[self file:file game:game custom:NO]], [kind isEqual:@"hero"]?1920:1024);
        if(image) result[kind]=image;
    }
    return result;
}
- (NSDictionary*)artworkForURL:(NSURL*)game title:(NSString*)title {
    return [self artworkForURL:game title:title local:[self localArtworkForURL:game]];
}
- (NSDictionary*)artworkForURL:(NSURL*)game title:(NSString*)title local:(NSDictionary*)local {
    NSMutableDictionary* result=[local mutableCopy];
    BOOL downloadedAny=NO;
    for(NSString* kind in @[@"cover",@"hero"]) {
#if TARGET_OS_OSX
        if([kind isEqual:@"hero"]) continue;
#endif
        if(result[kind]) continue;
        NSString* file=[kind stringByAppendingString:@".jpg"];
        NSString* attempt=[ArtworkKey(game) stringByAppendingString:kind];
        NSDate* last=attemptedGames[attempt];
        if(last && -last.timeIntervalSinceNow<60) continue;
        attemptedGames[attempt]=NSDate.date;
        BOOL hero=[kind isEqual:@"hero"];
        NSString* category=ArtworkCategory(hero);
        NSString* name=[CaraArtworkStore matchName:[self index:category] game:game title:title]; if(!name) continue;
        CaraArtImage* image=[self catalogImageNamed:name hero:hero];
        if(image) { [attemptedGames removeObjectForKey:attempt]; downloadedAny=YES; [ArtworkJPEG(image,.92) writeToURL:[self file:file game:game custom:NO] atomically:YES]; result[kind]=image; }
    }
    if(downloadedAny) [self trimCache];
    return result;
}
- (BOOL)importImage:(NSURL*)url forGame:(NSURL*)game hero:(BOOL)hero error:(NSError**)error {
    BOOL scoped=[url startAccessingSecurityScopedResource];
    NSNumber* size=nil; [url getResourceValue:&size forKey:NSURLFileSizeKey error:nil];
    NSData* data=nil; if(size && size.unsignedLongLongValue<=CaraArtworkMaxBytes) data=[NSData dataWithContentsOfURL:url options:NSDataReadingMappedIfSafe error:error];
    if(scoped) [url stopAccessingSecurityScopedResource];
    CaraArtImage* image=ArtworkImage(data,hero?1920:1024);
    if(!image) { if(error) *error=ArtworkError(@"Choose a supported image smaller than 12 MB and 100 megapixels."); return NO; }
    return [self saveArtworkImage:image forGame:game hero:hero error:error];
}
- (BOOL)saveArtworkImage:(CaraArtImage*)image forGame:(NSURL*)game hero:(BOOL)hero error:(NSError**)error {
    NSData* bytes=image?ArtworkJPEG(image,.92):nil;
    if (!bytes.length) {
        if(error) *error=ArtworkError(@"This image couldn’t be saved.");
        return NO;
    }
    return [bytes writeToURL:[self file:hero?@"hero.jpg":@"cover.jpg" game:game custom:YES]
        options:NSDataWritingAtomic error:error];
}
- (void)removeOverridesForGame:(NSURL*)game {
    for(NSString* file in @[@"cover.jpg",@"hero.jpg"]) [NSFileManager.defaultManager removeItemAtURL:[self file:file game:game custom:YES] error:nil];
}
@end
