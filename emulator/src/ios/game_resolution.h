// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#import <Foundation/Foundation.h>

inline unsigned CaraResolution(NSDictionary* overrides, NSUserDefaults* defaults) {
    NSNumber* value=overrides[@"internalResolution"];
    if (!value && overrides[@"glesSupersampling"])
        return [overrides[@"glesSupersampling"] boolValue] ? 2 : 1;
    value=value ?: [defaults objectForKey:@"internalResolution"];
    if (!value) return [defaults boolForKey:@"glesSupersampling"] ? 2 : 1;
    // Launch arguments and migrated preferences can be decimal strings.
    if ([value isKindOfClass:NSString.class]) {
        NSString* text=(NSString*)(id)value;
        if (text.length!=1) return 1;
        unichar digit=[text characterAtIndex:0];
        return digit>='1' && digit<='4' ? digit-'0' : 1;
    }
    const NSInteger factor=[value isKindOfClass:NSNumber.class] ? value.integerValue : 1;
    return factor>=1 && factor<=4 ? (unsigned)factor : 1;
}
