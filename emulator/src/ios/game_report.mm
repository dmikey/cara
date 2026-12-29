// SPDX-License-Identifier: GPL-2.0-or-later
#import "ios/game_report.h"
#if __has_include(<Network/proxy_config.h>)
#import <Network/proxy_config.h>
#endif
#import <WebKit/WebKit.h>
#import <Metal/Metal.h>
#include <sys/utsname.h>

// Only the bundled page can reach this bridge. No remote content runs with
// access to the draft. Reject redirects so a report never changes destination.
@interface CaraReportSender : NSObject <WKScriptMessageHandlerWithReply, NSURLSessionTaskDelegate, WKNavigationDelegate>
@property(nonatomic,copy) dispatch_block_t sent;
@end
@implementation CaraReportSender
- (void)URLSession:(NSURLSession*)session task:(NSURLSessionTask*)task
    willPerformHTTPRedirection:(NSHTTPURLResponse*)response newRequest:(NSURLRequest*)request
    completionHandler:(void (^)(NSURLRequest*))completion { completion(nil); }
- (void)webView:(WKWebView*)webView decidePolicyForNavigationAction:(WKNavigationAction*)action
    decisionHandler:(void (^)(WKNavigationActionPolicy))reply {
    reply(action.request.URL.isFileURL && action.targetFrame.isMainFrame ?
          WKNavigationActionPolicyAllow : WKNavigationActionPolicyCancel);
}
- (void)userContentController:(WKUserContentController*)controller didReceiveScriptMessage:(WKScriptMessage*)message
    replyHandler:(void (^)(id, NSString*))reply {
    if (!message.frameInfo.isMainFrame || !message.frameInfo.request.URL.isFileURL ||
        ![message.body isKindOfClass:NSDictionary.class] || ![message.body[@"reviewed"] isEqual:@YES]) {
        reply(nil,@"Invalid report"); return;
    }
    NSURL* url=[NSURL URLWithString:@"https://carareports.therad.ninja/api/reports"];
    NSMutableURLRequest* request=[NSMutableURLRequest requestWithURL:url];
    request.HTTPMethod=@"POST";
    [request setValue:@"application/json" forHTTPHeaderField:@"Content-Type"];
    [request setValue:@"https://carareports.therad.ninja" forHTTPHeaderField:@"Origin"];
    request.HTTPBody=[NSJSONSerialization dataWithJSONObject:message.body options:0 error:nil];
    NSURLSession* client=[NSURLSession sessionWithConfiguration:NSURLSessionConfiguration.ephemeralSessionConfiguration
        delegate:self delegateQueue:NSOperationQueue.mainQueue];
    [[client dataTaskWithRequest:request completionHandler:^(NSData* data, NSURLResponse* response,NSError* error) {
        NSInteger status=[(NSHTTPURLResponse*)response statusCode];
        id result=data ? [NSJSONSerialization JSONObjectWithData:data options:0 error:nil] : nil;
        if (!error && status/100==2 && [result isKindOfClass:NSDictionary.class] &&
            [result[@"ticket"] isKindOfClass:NSString.class] && [result[@"ticket"] length]) {
            reply(result,nil);
            if (self.sent) self.sent();
        } else reply(nil,status==429?@"429":@"Failed");
    }] resume];
    [client finishTasksAndInvalidate];
}
@end

@interface CaraReportPanel : UIViewController
@property(nonatomic,copy) dispatch_block_t resume;
@end
@implementation CaraReportPanel
- (void)closeReport {
    UINavigationController* menu=self.navigationController;
    if (!menu || menu.topViewController!=self || menu.isBeingDismissed) return;
    [menu dismissViewControllerAnimated:YES completion:self.resume];
}
@end

void CaraShowReport(UIViewController* presenter, NSString* key, NSString* settings, NSData* photo, NSString* game, dispatch_block_t resume) {
    if (!presenter || presenter.presentedViewController) return;
    UIDevice* device=UIDevice.currentDevice;
    struct utsname model{};
    uname(&model);
    NSString* platform=[NSString stringWithFormat:@"%@ · %s · %@ %@ · %@",device.model,model.machine,
        device.systemName,device.systemVersion,MTLCreateSystemDefaultDevice().name ?: @"GPU unknown"];
    NSString* details=CaraReportDetails(key,platform);
    if (settings.length) details=[details stringByAppendingFormat:@"\n%@",settings];
    if (key.length==16 && [key isEqual:[NSUserDefaults.standardUserDefaults stringForKey:@"reportInterruptedTitle"]])
        details=[details stringByAppendingString:@"\nPrevious session ended unexpectedly (cause unknown)"];
    NSString* image=[photo base64EncodedStringWithOptions:0] ?: @"";
    NSData* json=[NSJSONSerialization dataWithJSONObject:@{@"game":CaraReportGame(game,key),@"details":details,@"photo":image.length<=1800000?image:@""} options:0 error:nil];
    NSString* script=[@"window.caraDraft=" stringByAppendingString:[[NSString alloc] initWithData:json encoding:NSUTF8StringEncoding]];
    WKWebViewConfiguration* config=[WKWebViewConfiguration new];
    config.websiteDataStore=WKWebsiteDataStore.nonPersistentDataStore;
    CaraReportSender* sender=[CaraReportSender new];
    [config.userContentController addScriptMessageHandlerWithReply:sender contentWorld:WKContentWorld.pageWorld name:@"caraReport"];
    [config.userContentController addUserScript:[[WKUserScript alloc] initWithSource:script injectionTime:WKUserScriptInjectionTimeAtDocumentStart forMainFrameOnly:YES]];
    WKWebView* web=[[WKWebView alloc] initWithFrame:CGRectZero configuration:config];
    web.navigationDelegate=sender;
    NSURL* page=[NSBundle.mainBundle URLForResource:@"index" withExtension:@"html" subdirectory:@"Report"];
    [web loadFileURL:page allowingReadAccessToURL:page.URLByDeletingLastPathComponent];
    CaraReportPanel* panel=[CaraReportPanel new];
    panel.view=web;
    panel.title=@"Cara";
    web.scrollView.keyboardDismissMode=UIScrollViewKeyboardDismissModeInteractive;
    web.underPageBackgroundColor=UIColor.systemGroupedBackgroundColor;
    panel.view.tintColor=UIColor.systemTealColor;
    if (resume) {
        panel.resume=resume;
        panel.navigationItem.hidesBackButton=YES;
        panel.navigationItem.rightBarButtonItem=[[UIBarButtonItem alloc] initWithTitle:@"Back to game"
            style:UIBarButtonItemStyleDone target:panel action:@selector(closeReport)];
        __weak CaraReportPanel* weakPanel=panel;
        sender.sent=^{
            // Leave the receipt visible briefly. Failed requests stay on the review screen.
            dispatch_after(dispatch_time(DISPATCH_TIME_NOW,1500*NSEC_PER_MSEC),dispatch_get_main_queue(),^{
                [weakPanel closeReport];
            });
        };
        [(UINavigationController*)presenter pushViewController:panel animated:YES];
        return;
    }
    panel.navigationItem.rightBarButtonItem=[[UIBarButtonItem alloc] initWithBarButtonSystemItem:UIBarButtonSystemItemDone target:panel action:@selector(closeReport)];
    [presenter presentViewController:[[UINavigationController alloc] initWithRootViewController:panel] animated:YES completion:nil];
}
