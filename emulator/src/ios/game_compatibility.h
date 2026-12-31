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

// Bundled scalar reports only. No game files or network access during scrolling.
static inline NSDictionary* CaraEvidenceIndex() {
    static NSDictionary* index;
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        NSURL* url = [NSBundle.mainBundle URLForResource:@"GameEvidence" withExtension:@"json"];
        NSData* data = url ? [NSData dataWithContentsOfURL:url] : nil;
        id parsed = data ? [NSJSONSerialization JSONObjectWithData:data options:0 error:nil] : nil;
        if ([parsed isKindOfClass:NSDictionary.class]) index = parsed;
    });
    return index;
}

static inline NSString* CaraEvidenceEnvironment(NSDictionary* row) {
    // Historical evidence keeps its original engine ID for comparisons.
    NSString* cpu = row[@"cpu"];
    if ([cpu isEqual:@"FastInterp"] || [cpu isEqual:@"fastinterp"])
        cpu = @"CaraInterp";
    return [NSString stringWithFormat:@"%@ · %@ · %@ · %@%% guest clock · build %@",
            row[@"hardware"], cpu, row[@"renderer"], row[@"clock"], row[@"revision"]];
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
                    @"CaraInterp · OpenGL ES · 1× · 100% guest clock",
                @"performance": @"With a warm shader cache and an existing save, 960 refreshes "
                    @"averaged 16.74 ms. The slowest refresh took 45.72 ms.",
                @"issue": @"The original test build paused for about 25 seconds at startup and missed "
                    @"part of the loading icon. Both screens matched the reference at the "
                    @"checkpoints tested with the fix.",
                @"limits": @"These results cover startup only. Gameplay, other devices and other builds may differ.",
            },
        };
    });
    if (reports[titleID]) return reports[titleID];
    NSDictionary* row = [CaraEvidenceIndex()[titleID] lastObject];
    if (!row) return nil;
    BOOL played = [row[@"gameplay"] isEqual:@"pass"];
    return @{@"scope": played ? @"Gameplay tested" : @"Performance measured",
             @"environment": CaraEvidenceEnvironment(row),
             @"performance": [NSString stringWithFormat:@"%.2f ms per refresh over %@ intervals.",
                              [row[@"wall_ms"] doubleValue], row[@"intervals"]],
             @"limits": @"Results cover the tested sections only. Matching screens show repeatability across runs, not accuracy against a real 3DS."};
}

static inline NSDictionary* CaraCompatibilitySection(NSString* titleID) {
    NSDictionary* report = CaraCompatibilityReport(titleID);
    if (!report) {
        NSString* message = titleID ? @"No test report for this title ID"
                                    : @"Use Check File or open the game to identify it";
        return @{@"title":@"Compatibility",
                 @"rows":@[@{@"title":message, @"symbol":@"info.circle"}]};
    }
    NSMutableArray* rows = [@[
        @{@"title":report[@"scope"], @"subtitle":report[@"environment"], @"symbol":@"info.circle"},
        @{@"title":@"Measured performance", @"subtitle":report[@"performance"], @"symbol":@"speedometer"}
    ] mutableCopy];
    if (!report[@"issue"]) [rows removeLastObject];
    if (report[@"issue"]) [rows addObject:@{@"title":@"Known issue", @"subtitle":report[@"issue"],
                                            @"symbol":@"info.circle"}];
    NSMutableSet* seen = [NSMutableSet set];
    for (NSDictionary* run in [CaraEvidenceIndex()[titleID] reverseObjectEnumerator]) {
        if (run[@"predictive"] && ![run[@"predictive"] boolValue]) continue;
        NSArray* key = @[run[@"hardware"], run[@"renderer"], run[@"cpu"], run[@"scene"], run[@"cache"]];
        if ([seen containsObject:key]) continue;
        [seen addObject:key];
        NSString* device = run[@"hardware"];
        NSString* heading = [NSString stringWithFormat:@"%@ · %@ · %@", device, run[@"scene"], run[@"renderer"]];
        if ([device isEqual:@"iPad16,3"]) {
            NSString* scene = [run[@"scene"] isEqual:@"gameplay"] ? @"Gameplay" : @"Startup";
            heading = [NSString stringWithFormat:@"iPad Pro M4 · %@", scene];
            if ([run[@"cache"] isEqual:@"cold"]) heading = [heading stringByAppendingString:@" · Cold cache"];
            if ([run[@"cache"] isEqual:@"warm"]) heading = [heading stringByAppendingString:@" · Warm cache"];
        }
        NSMutableArray* lines = [NSMutableArray array];
        [lines addObject:CaraEvidenceEnvironment(run)];
        if (run[@"matched_workload"] && ![run[@"matched_workload"] boolValue])
            [lines addObject:@"The two runs differed. Compare timings with caution."];
        [lines addObject:[NSString stringWithFormat:@"%.2f ms per refresh · %@ intervals",
                          [run[@"wall_ms"] doubleValue],run[@"intervals"]]];
        if ([run[@"process_ms"] isKindOfClass:NSNumber.class])
            [lines addObject:[NSString stringWithFormat:@"CPU time per refresh · %.2f ms",
                              [run[@"process_ms"] doubleValue]]];
        if ([run[@"gpu_ms"] isKindOfClass:NSNumber.class])
            [lines addObject:[NSString stringWithFormat:@"GPU time per refresh · %.2f ms",
                              [run[@"gpu_ms"] doubleValue]]];
        if ([run[@"peak_mib"] isKindOfClass:NSNumber.class])
            [lines addObject:[NSString stringWithFormat:@"Peak memory · %@ MiB",run[@"peak_mib"]]];
        NSDictionary* pace = run[@"pacing"];
        if ([pace isKindOfClass:NSDictionary.class]) {
            [lines addObject:[NSString stringWithFormat:@"99%% of refreshes within %.2f ms · slowest %.2f ms at #%ld",
                [pace[@"p99"] doubleValue],[pace[@"worst"] doubleValue],
                (long)([run[@"first"] integerValue]+[pace[@"worst_offset"] integerValue])]];
        }
        if ([run[@"from_checkpoint"] boolValue])
            [lines addObject:@"Replayed from a gameplay checkpoint."];
        NSDictionary* full = run[@"full_replay"];
        if (full) [lines addObject:[NSString stringWithFormat:@"Full replay including lead-in · slowest %.2f ms at #%ld",
                    [full[@"pacing"][@"worst"] doubleValue], (long)[full[@"pacing"][@"worst_offset"] integerValue] + 1]];
        if ([run[@"prewarm_ms"] isKindOfClass:NSNumber.class])
            [lines addObject:[NSString stringWithFormat:@"Preparation before timing · %.2f ms",
                              [run[@"prewarm_ms"] doubleValue]]];
        if ([run[@"restored_programs"] integerValue] > 0)
            [lines addObject:[NSString stringWithFormat:@"%@ shaders prepared before play", run[@"restored_programs"]]];
        if (![device isEqual:@"iPad16,3"] && ![run[@"cache"] isEqual:@"unknown"])
            [lines addObject:[NSString stringWithFormat:@"Shader cache · %@",run[@"cache"]]];
        if ([run[@"shader_ms"] isKindOfClass:NSNumber.class] && [run[@"shader_ms"] doubleValue] > 0)
            [lines addObject:[NSString stringWithFormat:@"Shader compilation · %.2f ms total",[run[@"shader_ms"] doubleValue]]];
        [lines addObject:[NSString stringWithFormat:@"Top screen · %@\nBottom screen · %@\nGameplay · %@",
                          run[@"top"],run[@"bottom"],run[@"gameplay"]]];
        if ([run[@"recommendation"] isEqual:@"predictive warmup"])
            [lines addObject:@"Recommended for this model · Automatic game tuning at 1× with a fixed 100% clock, normal speed and frame skip off. Both screens matched at refreshes 600 and 960."];
        NSDictionary* diff = run[@"regression"];
        if ([diff isKindOfClass:NSDictionary.class] && [diff[@"review"] count])
            [lines addObject:[NSString stringWithFormat:@"Check for a regression since %@ · %@",
                diff[@"previous"],[diff[@"review"] componentsJoinedByString:@", "]]];
        [rows addObject:@{@"title":heading, @"subtitle":[lines componentsJoinedByString:@"\n"],
                          @"symbol":@"chart.bar"}];
    }
    return @{@"title":@"Compatibility", @"rows":rows, @"footer":report[@"limits"]};
}

// Summarize the strongest verified result for this exact title. A timed
// startup is not proof of playable graphics. Keep the tested platform visible.
static inline NSDictionary* CaraPlayerReport(NSString* titleID) {
    if (!titleID) return nil;
    NSArray* runs=CaraEvidenceIndex()[titleID];
    BOOL ipadStartup=NO, macStartup=NO;
    NSMutableSet* evaluated=[NSMutableSet set];
    for (NSDictionary* run in runs.reverseObjectEnumerator) {
        BOOL ipad=[run[@"hardware"] isEqual:@"iPad16,3"];
        BOOL mac=[run[@"hardware"] isEqual:@"M1"];
        if (!ipad && !mac) continue;
        if ([run[@"scene"] isEqual:@"startup"] && [run[@"boot"] isEqual:@"refreshes observed"]) {
            if (ipad) ipadStartup=YES;
            if (mac) macStartup=YES;
        }
        if (![run[@"scene"] isEqual:@"gameplay"] || [evaluated containsObject:run[@"hardware"]]) continue;
        [evaluated addObject:run[@"hardware"]];
        if (![run[@"gameplay"] isEqual:@"pass"]) continue;
        BOOL both=[run[@"top"] hasPrefix:@"matched "] && [run[@"bottom"] hasPrefix:@"matched "];
        return @{@"title":ipad ? @"Playable on iPad" : @"Playable on Mac",
                 @"subtitle":both ? @"Early gameplay worked on both screens." : @"Early gameplay worked.",
                 @"symbol":@"checkmark.circle.fill", @"playable":@YES};
    }
    if (ipadStartup || macStartup)
        return @{@"title":ipadStartup ? @"Starts on iPad" : @"Starts on Mac",
                 @"subtitle":@"Gameplay hasn’t been verified.", @"symbol":@"info.circle.fill"};
    return nil;
}
