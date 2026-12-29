// SPDX-License-Identifier: GPL-2.0-or-later
#import "ios/game_compatibility.h"
#include <cassert>
int main() {
    @autoreleasepool {
        NSDictionary* index = CaraEvidenceIndex();
        assert(index.count >= 137);
        for (NSString* key in index) {
            NSDictionary* section = CaraCompatibilitySection(key);
            assert([section[@"rows"] count] >= 2);
            assert([section[@"footer"] length]);
        }
        NSString* report = [CaraCompatibilitySection(@"0004000000055F00") description];
        assert([report containsString:@"Automatic game tuning"]);
        assert([report containsString:@"#310"]);
        assert(!CaraCompatibilityReport(@"00040000ABCDEF01"));
        NSLog(@"%lu reports verified",index.count);
    }
}
