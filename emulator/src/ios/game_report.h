// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#import <Foundation/Foundation.h>

// Keep diagnostics in the URL fragment, outside the HTTP request. The form
// removes the fragment, shows editable text and waits for explicit submission.
static inline NSURL* CaraReportURL(NSString* titleID, NSString* platform) {
    NSString* key=@"Unknown";
    if (titleID.length==16 && [titleID rangeOfCharacterFromSet:
            [NSCharacterSet characterSetWithCharactersInString:@"0123456789ABCDEFabcdef"].invertedSet].location==NSNotFound)
        key=titleID.uppercaseString;
    NSDictionary* info=NSBundle.mainBundle.infoDictionary;
    NSString* body=[NSString stringWithFormat:@"Cara %@ (build %@)\n%@\nGame ID: %@",
         info[@"CFBundleShortVersionString"] ?: @"development", info[@"CFBundleVersion"] ?: @"unknown",
         platform, key];
    NSCharacterSet* safe=[NSCharacterSet characterSetWithCharactersInString:
        @"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-._~"];
    return [NSURL URLWithString:[@"https://carareports.therad.ninja/#diagnostics="
        stringByAppendingString:[body stringByAddingPercentEncodingWithAllowedCharacters:safe]]];
}

#if TARGET_OS_IOS
#import <UIKit/UIKit.h>
#import <SafariServices/SafariServices.h>
static inline void CaraShowReport(UIViewController* presenter, NSString* key, NSString* settings) {
    if (!presenter || presenter.presentedViewController) return;
    UIDevice* device=UIDevice.currentDevice;
    NSString* platform=[NSString stringWithFormat:@"%@ · %@ %@",device.model,device.systemName,device.systemVersion];
    if (settings.length) platform=[platform stringByAppendingFormat:@"\n%@",settings];
    SFSafariViewController* form=[[SFSafariViewController alloc] initWithURL:CaraReportURL(key,platform)];
    form.dismissButtonStyle=SFSafariViewControllerDismissButtonStyleDone;
    [presenter presentViewController:form animated:YES completion:nil];
}
#endif
