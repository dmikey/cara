// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#import <TargetConditionals.h>
#if TARGET_OS_OSX
#import <Cocoa/Cocoa.h>
typedef NSImage CaraArtImage;
#else
#import <UIKit/UIKit.h>
typedef UIImage CaraArtImage;
#endif

// Use the serial artwork queue for catalog operations. Local image reads may run independently.
@interface CaraArtworkStore : NSObject
- (instancetype)initWithRoot:(NSURL*)root;
// Returns decoded images from disk only, with custom images taking priority.
- (NSDictionary*)localArtworkForURL:(NSURL*)game;
- (NSDictionary*)artworkForURL:(NSURL*)game title:(NSString*)title;
- (NSDictionary*)artworkForURL:(NSURL*)game title:(NSString*)title local:(NSDictionary*)local;
- (NSArray<NSString*>*)catalogNamesForHero:(BOOL)hero;
- (CaraArtImage*)catalogImageNamed:(NSString*)name hero:(BOOL)hero;
- (BOOL)saveArtworkImage:(CaraArtImage*)image forGame:(NSURL*)game hero:(BOOL)hero error:(NSError**)error;
- (BOOL)importImage:(NSURL*)image forGame:(NSURL*)game hero:(BOOL)hero error:(NSError**)error;
- (void)removeOverridesForGame:(NSURL*)game;
+ (NSString*)normalizedTitle:(NSString*)title;
+ (NSString*)matchName:(NSArray<NSString*>*)names game:(NSURL*)game title:(NSString*)title;
@end
