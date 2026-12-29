// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#import <Foundation/Foundation.h>

// Offline test notes belong to an exact regional program ID. Reuse the library
// scan's file attributes so scrolling never opens, hashes or probes a cartridge.
static inline NSString* CaraCurrentTitleID(NSDictionary* info, NSDate* modified,
                                          unsigned long long size) {
    // Check File can identify a game before its first launch. Prefer that
    // result when current, without altering the metadata used by save states.
    if (!modified || !size) return nil;
    const auto matches = [&](id timestamp, id bytes) {
        return [timestamp isKindOfClass:NSDate.class] && [timestamp isEqualToDate:modified] &&
               [bytes isKindOfClass:NSNumber.class] && [bytes isEqualToNumber:@(size)];
    };
    const bool checked = matches(info[@"checkedModified"], info[@"checkedSize"]);
    if (!checked && !matches(info[@"romModified"], info[@"romSize"])) return nil;
    NSString* title = checked ? info[@"checkedTitleID"] : info[@"titleID"];
    if (![title isKindOfClass:NSString.class] || title.length != 16) return nil;
    for (NSUInteger i = 0; i < title.length; ++i) {
        const unichar c = [title characterAtIndex:i];
        if (!(('0' <= c && c <= '9') || ('A' <= c && c <= 'F') ||
              ('a' <= c && c <= 'f'))) return nil;
    }
    return [title isEqualToString:@"0000000000000000"] ? nil : title.uppercaseString;
}

// M1 OpenGL library transfer tests, heap variant. Mean elapsed time is the
// difference between the counters at refreshes 1 and 1200 divided by 1199.
static inline NSDictionary* CaraMacTransferReport(NSString* elapsed) {
    return @{
        @"scope": @"Mac test only",
        @"environment": @"Mac (M1) · Private transfer test build (source 9c673c11)\n"
            @"JIT · OpenGL 4.1 · 100% guest clock",
        @"performance": [NSString stringWithFormat:@"Startup averaged %@ ms per refresh "
            @"across 1,199 intervals, including screen captures.", elapsed],
        @"issue": @"The earlier build rejected a graphics transfer. The test build handled it, "
            @"and five screen captures matched the earlier build.",
        @"limits": @"Mac startup only. This test does not cover gameplay or performance on iPhone or iPad.",
    };
}

static inline NSDictionary* CaraCompatibilityReport(NSString* titleID) {
    if (!titleID) return nil;
    static NSDictionary* reports;
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        // Compare refresh times only. A display refresh is not a game frame.
        reports = @{
            @"000400000017EA00": CaraMacTransferReport(@"17.19"), // Hyrule Warriors Legends USA
            @"0004000000081E00": CaraMacTransferReport(@"21.36"), // Metal Gear Solid 3D USA
            // Dark Moon USA. M4 GLES startup report, control240 and finalwarm960.
            @"0004000000055F00": @{
                @"scope": @"Startup tested",
                @"environment": @"iPad Pro (M4) · Private build based on build 9 (70208385)\n"
                    @"FastInterp · OpenGL ES · 1× · 100% guest clock",
                @"performance": @"With a warm shader cache and an existing save, 960 refreshes "
                    @"averaged 16.74 ms. The slowest refresh took 45.72 ms.",
                @"issue": @"The original test build paused for about 25 seconds at startup and missed "
                    @"part of the loading icon. Both screens matched the reference at the "
                    @"checkpoints tested with the fix.",
                @"limits": @"These results cover startup only. Gameplay, other devices and other builds may differ.",
            },
        };
    });
    return reports[titleID];
}

static inline NSDictionary* CaraCompatibilitySection(NSString* titleID) {
    NSDictionary* report = CaraCompatibilityReport(titleID);
    if (!report) {
        NSString* message = titleID ? @"No test report for this title ID"
                                    : @"Use Check File or open the game to identify it";
        return @{@"title":@"Compatibility",
                 @"rows":@[@{@"title":message, @"symbol":@"info.circle"}]};
    }
    return @{@"title":@"Compatibility",
             @"rows":@[
                 @{@"title":report[@"scope"], @"subtitle":report[@"environment"],
                   @"symbol":@"checkmark.circle"},
                 @{@"title":@"Measured performance", @"subtitle":report[@"performance"],
                   @"symbol":@"speedometer"},
                 @{@"title":@"Known issue", @"subtitle":report[@"issue"],
                   @"symbol":@"info.circle"}],
             @"footer":report[@"limits"]};
}
