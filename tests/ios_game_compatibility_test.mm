// SPDX-License-Identifier: GPL-2.0-or-later
// clang++ -std=c++20 -fobjc-arc -framework Foundation -Iemulator/src tests/ios_game_compatibility_test.mm -o /tmp/cara-compatibility-test
#import "ios/game_compatibility.h"
#include <cassert>

int main() {
    @autoreleasepool {
        for (NSString* legacy in @[@"FastInterp", @"fastinterp", @"CaraInterp", @"JIT"]) {
            NSDictionary* row = @{@"cpu":legacy, @"clock":@100, @"renderer":@"GLES",
                                  @"hardware":@"iPad", @"revision":@"test"};
            NSString* expected = [legacy isEqual:@"JIT"] ? @"JIT" : @"CaraInterp";
            assert([CaraEvidenceEnvironment(row) containsString:expected]);
            assert([row[@"cpu"] isEqual:legacy]);
        }
        NSDate* date = [NSDate dateWithTimeIntervalSince1970:1234];
        NSString* darkMoon = @"0004000000055F00";
        NSMutableDictionary* info = [@{@"titleID":darkMoon.lowercaseString,
                                       @"romSize":@42, @"romModified":date} mutableCopy];
        NSString* key = CaraCurrentTitleID(info, date, 42);
        assert([key isEqualToString:darkMoon]);
        NSDictionary* report = CaraCompatibilityReport(key);
        assert([report[@"scope"] isEqualToString:@"Startup tested"]);
        assert([report[@"environment"] containsString:@"M4"]);
        assert([report[@"environment"] containsString:@"build 9"]);
        assert([report[@"performance"] containsString:@"16.74 ms"]);
        assert([report[@"issue"] length] > 0);
        // The bundled evidence adds more rows after the original summary.
        NSArray* rows = CaraCompatibilitySection(key)[@"rows"];
        assert(rows.count >= 3);
        assert([rows[0][@"title"] isEqual:report[@"scope"]]);
        assert([rows[0][@"subtitle"] isEqual:report[@"environment"]]);
        assert([rows[1][@"subtitle"] isEqual:report[@"performance"]]);
        assert([rows[2][@"title"] isEqual:@"Known issue"]);
        assert([rows[2][@"subtitle"] isEqual:report[@"issue"]]);
        assert(!CaraCurrentTitleID(info, [date dateByAddingTimeInterval:1], 42));
        assert(!CaraCurrentTitleID(info, date, 43));
        assert(!CaraCurrentTitleID(@{}, date, 42));
        NSDictionary* checked = @{@"checkedTitleID":@"000400000017EA00",
                                  @"checkedModified":date, @"checkedSize":@42};
        NSString* hyrule = CaraCurrentTitleID(checked, date, 42);
        assert(!CaraCurrentTitleID(checked, date, 43));
        assert([CaraCompatibilityReport(hyrule)[@"performance"] containsString:@"17.19"]);
        assert([CaraCompatibilitySection(hyrule)[@"footer"] containsString:@"Mac startup only"]);
        assert([CaraCompatibilityReport(@"0004000000081E00")[@"performance"] containsString:@"21.36"]);
        for (id bad in @[@"", @"0004000000055F0", @"0004000000055F00 ",
                         @"0000000000000000", @"0004000000055G00", @3, NSNull.null]) {
            info[@"titleID"] = bad;
            assert(!CaraCurrentTitleID(info, date, 42));
        }
        info[@"titleID"] = @"0004000000055F01";
        info[@"displayTitle"] = @"Luigi’s Mansion: Dark Moon";
        NSString* other = CaraCurrentTitleID(info, date, 42);
        assert(other && !CaraCompatibilityReport(other));
        assert([CaraCompatibilitySection(other)[@"rows"] count] == 1);
        assert(![CaraCompatibilitySection(other) isEqual:CaraCompatibilitySection(nil)]);
    }
}
