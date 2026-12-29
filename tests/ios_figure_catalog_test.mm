// SPDX-License-Identifier: GPL-2.0-or-later
#import "ios/figure_catalog.h"
#include <cassert>

int main(int argc, char** argv) {
    @autoreleasepool {
        assert(argc == 3);
        NSData* live = [NSData dataWithContentsOfFile:@(argv[1])];
        NSData* local = [NSData dataWithContentsOfFile:@(argv[2])];
        NSDictionary* rows = CaraReadCatalog(live);
        NSDictionary* offline = [NSJSONSerialization JSONObjectWithData:local options:0 error:nil];
        NSString* key = @"0014000002670102";
        assert([offline[key][0] isEqual:@"Waluigi"]);
        assert([rows[key] isEqual:offline[key]]);
        assert(rows.count >= offline.count);
        assert(!CaraReadCatalog([live subdataWithRange:NSMakeRange(0, live.length / 2)]));
        NSDictionary* parsed = [NSJSONSerialization JSONObjectWithData:live options:0 error:nil];
        NSMutableArray* list = [parsed[@"amiibo"] mutableCopy];
        for (id invalid in @[list[1], NSNull.null, @{@"head":@"bad"}]) {
            list[0] = invalid;
            assert(!CaraReadCatalog([NSJSONSerialization dataWithJSONObject:@{@"amiibo":list} options:0 error:nil]));
        }
        NSLog(@"Matched Waluigi in %lu online and %lu offline entries", rows.count, offline.count);
    }
}
