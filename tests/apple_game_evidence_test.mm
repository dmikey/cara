// SPDX-License-Identifier: GPL-2.0-or-later
#import "ios/game_compatibility.h"
#import "ios/game_report.h"
#include <cassert>
int main() {
    @autoreleasepool {
        assert([CaraReportGame(@"  WarioWare Gold  ",nil) isEqual:@"WarioWare Gold"]);
        assert([CaraReportGame(nil,@"00040000001d1c00") isEqual:@"Game 00040000001D1C00"]);
        assert([CaraReportGame(@" ",@"private.3ds") isEqual:@"Unidentified game"]);
        NSURL* draft=CaraReportURL(@"0004000000147100",@"iPad");
        assert([draft.host isEqual:@"carareports.therad.ninja"] && [draft.scheme isEqual:@"https"]);
        assert(!draft.query && [draft.fragment hasPrefix:@"diagnostics="]);
        assert([draft.absoluteString containsString:@"0004000000147100"]);
        assert(![CaraReportURL(@"my-private.3ds",@"Mac").absoluteString containsString:@"private"]);
        NSDictionary* index = CaraEvidenceIndex();
        assert(index.count >= 137);
        for (NSString* key in index) {
            NSDictionary* section = CaraCompatibilitySection(key);
            NSDictionary* summary = CaraPlayerReport(key);
            assert([summary[@"subtitle"] length]);
            bool played = [index[key] filteredArrayUsingPredicate:
                [NSPredicate predicateWithFormat:@"gameplay == 'pass'"]].count > 0;
            assert([summary[@"playable"] boolValue] == played);
            assert([summary[@"title"] hasPrefix:played ? @"Playable on " : @"Starts on "]);
            assert([summary[@"subtitle"] length] < 64);
            assert(![summary[@"subtitle"] containsString:@"ms "]);
            assert([section[@"rows"] count] >= 2);
            assert([section[@"footer"] length]);
        }
        assert([CaraPlayerReport(@"0004000000055F00")[@"title"] isEqual:@"Starts on iPad"]);
        assert([CaraPlayerReport(@"0004000000147100")[@"title"] isEqual:@"Playable on iPad"]);
        NSString* report = [CaraCompatibilitySection(@"0004000000055F00") description];
        assert([report containsString:@"Automatic game tuning"]);
        assert([report containsString:@"#310"]);
        NSString* mario = [CaraCompatibilitySection(@"0004000000137E00") description];
        for (NSString* label in @[@"Cold cache", @"Warm cache", @"Gameplay tested",
                                   @"#3086", @"#272", @"matched pair"]) {
            assert([mario containsString:label]);
        }
        for (NSString* title in @[@"0004000000147100", @"00040000001D1C00",
                                 @"0004000000030800", @"0004000000049000",
                                 @"000400000010BF00"]) {
            NSDictionary* section = CaraCompatibilitySection(title);
            assert([section[@"rows"][0][@"title"] isEqual:@"Gameplay tested"]);
            NSArray* titles = [section[@"rows"] valueForKey:@"title"];
            assert([titles containsObject:@"iPad Pro M4 · Gameplay · Cold cache"]);
            assert([titles containsObject:@"iPad Pro M4 · Gameplay · Warm cache"]);
        }
        assert(!CaraPlayerReport(nil) && !CaraPlayerReport(@"00040000ABCDEF01"));
        assert(!CaraCompatibilityReport(@"00040000ABCDEF01"));
        NSLog(@"%lu reports verified",index.count);
    }
}
