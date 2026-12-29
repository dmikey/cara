// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#import <UIKit/UIKit.h>
#include "figure_identity.h"
#import "figure_catalog.h"

// The public model is common to all copies of a figure. The card never receives
// the scanned UID, guest memory or any writable NFC data.
static NSString* CaraModelKey(const std::array<uint8_t,7>& bytes) {
    NSMutableString* key=[NSMutableString stringWithCapacity:16];
    for (uint8_t b : bytes) [key appendFormat:@"%02x", unsigned(b)];
    [key appendString:@"02"];
    return [key copy];
}
static NSArray* CaraFigureDetails(NSString* key) {
    static NSDictionary* catalog;
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        NSURL* url=[NSBundle.mainBundle URLForResource:@"Figures" withExtension:@"json"];
        NSData* data=url?[NSData dataWithContentsOfURL:url]:nil;
        id obj=data?[NSJSONSerialization JSONObjectWithData:data options:0 error:nil]:nil;
        if ([obj isKindOfClass:NSDictionary.class]) catalog=obj;
    });
    NSArray* entry=catalog[key];
    return [entry isKindOfClass:NSArray.class] && entry.count==3?entry:nil;
}

@interface CaraFigureCard : UIViewController
@property(copy,nonatomic) NSString* modelKey;
@property(copy,nonatomic) void (^finished)(BOOL again);
@property(strong,nonatomic) NSURLSessionDataTask* download;
@end
@implementation CaraFigureCard
- (void)showImageIn:(UIImageView*)image {
    NSString* key=self.modelKey;
    NSURL* caches=[NSFileManager.defaultManager URLsForDirectory:NSCachesDirectory inDomains:NSUserDomainMask].firstObject;
    NSURL* local=[caches URLByAppendingPathComponent:[NSString stringWithFormat:@"figure-v1-%@.png",key]];
    UIImage* cached=[UIImage imageWithContentsOfFile:local.path];
    if (cached) { image.image=cached; return; }
    NSString* url=[NSString stringWithFormat:@"https://raw.githubusercontent.com/8bitDream/AmiiboAPI/master/images/icon_%@-%@.png",
        [key substringToIndex:8],[key substringFromIndex:8]];
    NSMutableURLRequest* request=[NSMutableURLRequest requestWithURL:[NSURL URLWithString:url]];
    request.timeoutInterval=8;
    request.HTTPShouldHandleCookies=NO;
    __weak UIImageView* weakImage=image;
    self.download=[NSURLSession.sharedSession dataTaskWithRequest:request completionHandler:^(NSData* data,NSURLResponse* reply,NSError* error) {
        if (error || ![reply isKindOfClass:NSHTTPURLResponse.class] ||
            ((NSHTTPURLResponse*)reply).statusCode!=200 || ![reply.MIMEType isEqual:@"image/png"] ||
            data.length>4*1024*1024) return;
        UIImage* art=[UIImage imageWithData:data];
        if (!art || art.size.width>2048 || art.size.height>2048) return;
        [data writeToURL:local options:NSDataWritingAtomic error:nil];
        dispatch_async(dispatch_get_main_queue(), ^{ weakImage.image=art; });
    }];
    [self.download resume];
}
- (void)viewDidLoad {
    [super viewDidLoad];
    self.view.backgroundColor=UIColor.systemBackgroundColor;
    NSArray* details=CaraFigureDetails(self.modelKey);
    UIColor* accent=[UIColor colorWithRed:.39 green:.25 blue:.78 alpha:1];
    UILabel* (^caption)(NSString*,UIFontTextStyle)=^UILabel*(NSString* text,UIFontTextStyle style){
        UILabel* label=[UILabel new]; label.text=text;
        label.font=[UIFont preferredFontForTextStyle:style];
        label.adjustsFontForContentSizeCategory=YES; label.textAlignment=NSTextAlignmentCenter;
        label.numberOfLines=0; return label;
    };
    UILabel* status=caption(@"✓  amiibo scanned",UIFontTextStyleSubheadline);
    status.textColor=accent;
    UIImageView* art=[[UIImageView alloc] initWithImage:[UIImage systemImageNamed:@"wave.3.right.circle.fill"]];
    art.tintColor=accent; art.contentMode=UIViewContentModeScaleAspectFit;
    art.isAccessibilityElement=NO;
    [art setContentCompressionResistancePriority:UILayoutPriorityDefaultLow forAxis:UILayoutConstraintAxisHorizontal];
    [art setContentCompressionResistancePriority:UILayoutPriorityDefaultLow forAxis:UILayoutConstraintAxisVertical];
    art.backgroundColor=[accent colorWithAlphaComponent:.08]; art.layer.cornerRadius=24;
    art.clipsToBounds=YES;
    UILabel* name=caption(details?details[0]:@"Unknown amiibo",UIFontTextStyleTitle1);
    name.accessibilityTraits=UIAccessibilityTraitHeader;
    NSString* info=details?[NSString stringWithFormat:@"%@  ·  %@",details[1],details[2]]:@"No entry in the local catalog";
    UILabel* series=caption(info,UIFontTextStyleBody);
    series.textColor=UIColor.secondaryLabelColor;
    UILabel* model=caption([NSString stringWithFormat:@"Model %@  ·  Read only",[[self.modelKey substringWithRange:NSMakeRange(8,4)] uppercaseString]],UIFontTextStyleFootnote);
    model.textColor=UIColor.secondaryLabelColor;
    __weak CaraFigureCard* owner=self;
    UIButton* (^button)(NSString*,BOOL)=^UIButton*(NSString* title,BOOL again){
        UIButtonConfiguration* cfg=again?[UIButtonConfiguration tintedButtonConfiguration]:[UIButtonConfiguration filledButtonConfiguration];
        cfg.title=title; cfg.baseBackgroundColor=accent; cfg.cornerStyle=UIButtonConfigurationCornerStyleCapsule;
        cfg.buttonSize=UIButtonConfigurationSizeLarge;
        return [UIButton buttonWithConfiguration:cfg primaryAction:[UIAction actionWithTitle:title image:nil identifier:nil handler:^(UIAction* action){
            CaraFigureCard* card=owner;
            [card dismissViewControllerAnimated:YES completion:^{ if (card.finished) card.finished(again); }];
        }]];
    };
    UIScrollView* scroll=[UIScrollView new]; scroll.translatesAutoresizingMaskIntoConstraints=NO;
    [self.view addSubview:scroll];
    UIStackView* stack=[[UIStackView alloc] initWithArrangedSubviews:@[status,art,name,series,model,button(@"Scan another",YES),button(@"Done",NO)]];
    stack.axis=UILayoutConstraintAxisVertical; stack.spacing=12;
    [stack setCustomSpacing:4 afterView:name]; [stack setCustomSpacing:22 afterView:model];
    stack.translatesAutoresizingMaskIntoConstraints=NO; [scroll addSubview:stack];
    UILayoutGuide* safe=self.view.safeAreaLayoutGuide;
    [NSLayoutConstraint activateConstraints:@[
        [scroll.topAnchor constraintEqualToAnchor:safe.topAnchor],
        [scroll.bottomAnchor constraintEqualToAnchor:safe.bottomAnchor],
        [scroll.leadingAnchor constraintEqualToAnchor:safe.leadingAnchor],
        [scroll.trailingAnchor constraintEqualToAnchor:safe.trailingAnchor],
        [stack.leadingAnchor constraintEqualToAnchor:scroll.contentLayoutGuide.leadingAnchor constant:24],
        [stack.trailingAnchor constraintEqualToAnchor:scroll.contentLayoutGuide.trailingAnchor constant:-24],
        [stack.widthAnchor constraintEqualToAnchor:scroll.frameLayoutGuide.widthAnchor constant:-48],
        [stack.topAnchor constraintEqualToAnchor:scroll.contentLayoutGuide.topAnchor constant:24],
        [stack.bottomAnchor constraintEqualToAnchor:scroll.contentLayoutGuide.bottomAnchor constant:-24],
        [art.heightAnchor constraintEqualToAnchor:scroll.frameLayoutGuide.heightAnchor multiplier:.42]
    ]];
    if (details) [self showImageIn:art];
    CaraRefreshCatalog(self.modelKey, ^(NSArray* live) {
        if (!owner) return;
        name.text=live[0];
        series.text=[NSString stringWithFormat:@"%@  ·  %@",live[1],live[2]];
        if (!details) [owner showImageIn:art];
    });
}
- (void)dealloc { [_download cancel]; }
@end
