// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#import <Foundation/Foundation.h>

// A draft only. Do not include filenames, user-edited titles, unique device
// identifiers, save contents or logs. The mail app owns review and sending.
static inline NSURL* CaraReportDraft(NSString* titleID, NSString* platform) {
    NSString* key=@"Unknown";
    if (titleID.length==16 && [titleID rangeOfCharacterFromSet:
            [NSCharacterSet characterSetWithCharactersInString:@"0123456789ABCDEFabcdef"].invertedSet].location==NSNotFound)
        key=titleID.uppercaseString;
    NSDictionary* info=NSBundle.mainBundle.infoDictionary;
    NSString* body=[NSString stringWithFormat:
        @"Game name:\r\nWhat happened?\r\n\r\nHow can we repeat it?\r\n\r\n"
         "Cara %@ (build %@)\r\n%@\r\nGame ID: %@",
         info[@"CFBundleShortVersionString"] ?: @"development", info[@"CFBundleVersion"] ?: @"unknown",
         platform, key];
    NSCharacterSet* safe=[NSCharacterSet characterSetWithCharactersInString:
        @"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-._~"];
    return [NSURL URLWithString:[@"mailto:hello@therad.ninja?subject=Cara%20game%20report&body="
        stringByAppendingString:[body stringByAddingPercentEncodingWithAllowedCharacters:safe]]];
}
