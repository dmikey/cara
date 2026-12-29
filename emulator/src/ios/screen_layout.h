// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#import <UIKit/UIKit.h>
#import "ios/skin_layout.h"

// Keep one emulation session. The external scene hosts its existing GPU layers.
static __weak UIView* CaraExternalHost;
static NSString* const CaraDisplayChanged=@"CaraDisplayChanged";
@interface CaraDisplayController : UIViewController
@end
@implementation CaraDisplayController
- (void)viewDidLayoutSubviews {
    [super viewDidLayoutSubviews];
    if (CaraExternalHost==self.view)
        [NSNotificationCenter.defaultCenter postNotificationName:CaraDisplayChanged object:nil];
}
@end
@interface CaraDisplayDelegate : UIResponder <UIWindowSceneDelegate>
@property(nonatomic,strong) UIWindow* window;
@end
@implementation CaraDisplayDelegate
- (void)scene:(UIScene*)scene willConnectToSession:(UISceneSession*)session options:(UISceneConnectionOptions*)options {
    self.window=[[UIWindow alloc] initWithWindowScene:(UIWindowScene*)scene];
    self.window.rootViewController=[CaraDisplayController new];
    CaraExternalHost=self.window.rootViewController.view;
    CaraExternalHost.backgroundColor=UIColor.blackColor;
    self.window.hidden=NO;
    [NSNotificationCenter.defaultCenter postNotificationName:CaraDisplayChanged object:nil];
}
- (void)sceneDidDisconnect:(UIScene*)scene {
    if (CaraExternalHost==self.window.rootViewController.view) {
        CaraExternalHost=nil;
        [NSNotificationCenter.defaultCenter postNotificationName:CaraDisplayChanged object:nil];
    }
    self.window=nil;
}
@end

static NSString* CaraScreenKey(NSInteger mode,BOOL wide) {
    return [NSString stringWithFormat:@"screenLayout.v1.%@.%@",(@[@"touch",@"controller",@"external"])[mode],wide?@"wide":@"tall"];
}
struct CaraScreenPair { CGRect upper,lower; };
static CaraScreenPair CaraDefaultPair(CGRect area) {
    BOOL wide=area.size.width>area.size.height;
    CGRect first,second;
    CGRectDivide(area,&first,&second,wide?area.size.width*5/9:area.size.height/2,wide?CGRectMinXEdge:CGRectMinYEdge);
    return {CaraAspectFit(CGSizeMake(400,240),first),CaraAspectFit(CGSizeMake(320,240),second)};
}
static NSArray* CaraEncodePair(CaraScreenPair pair,CGRect area) {
    NSMutableArray* result=[NSMutableArray array];
    for (CGRect rect : (CGRect[]){pair.upper,pair.lower}) {
        [result addObjectsFromArray:@[@((rect.origin.x-area.origin.x)/area.size.width),
            @((rect.origin.y-area.origin.y)/area.size.height),@(rect.size.width/area.size.width),@(rect.size.height/area.size.height)]];
    }
    return result;
}
static bool CaraDecodePair(NSArray* values,CGRect area,CaraScreenPair& pair) {
    if (![values isKindOfClass:NSArray.class] || values.count!=8 || CGRectIsEmpty(area)) return false;
    for (id n in values) if (![n isKindOfClass:NSNumber.class] || !([n doubleValue]>=0 && [n doubleValue]<=1.000001)) return false;
    CaraScreenPair result;
    for (int i=0;i<8;i+=4) {
        CGFloat x=[values[i] doubleValue],y=[values[i+1] doubleValue],w=[values[i+2] doubleValue],h=[values[i+3] doubleValue];
        if (w<.025 || h<.025 || x+w>1.000001 || y+h>1.000001) return false;
        CGRect box=CGRectMake(area.origin.x+x*area.size.width,area.origin.y+y*area.size.height,w*area.size.width,h*area.size.height);
        (i?result.lower:result.upper)=CaraAspectFit(CGSizeMake(i?320:400,240),box);
    }
    if (CGRectIntersectsRect(CGRectInset(result.upper,.01,.01),result.lower)) return false;
    pair=result;
    return true;
}

@interface CaraScreenEditor : UIViewController
@property(nonatomic) CGSize deviceSize;
@property(nonatomic) NSInteger initialMode;
@property(nonatomic,copy) void (^saved)(void);
@property(nonatomic,copy) CaraScreenPair (^skinFrames)(NSInteger,BOOL,CGRect);
@end
@implementation CaraScreenEditor {
    UISegmentedControl *mode,*direction,*selection;
    UIView* canvas;
    UILabel *upper,*lower,*hint;
    UIButton* reset;
    UISlider* sizeSlider;
    NSMutableDictionary* drafts;
    CGRect original;
    BOOL sizing;
}
- (void)viewDidLoad {
    [super viewDidLoad];
    self.title=@"Screen Layout";
    self.view.backgroundColor=UIColor.systemGroupedBackgroundColor;
    self.navigationItem.rightBarButtonItem=[[UIBarButtonItem alloc] initWithBarButtonSystemItem:UIBarButtonSystemItemSave target:self action:@selector(save)];
    drafts=[NSMutableDictionary dictionary];
    mode=[[UISegmentedControl alloc] initWithItems:@[@"Touch",@"Controller",@"External"]];
    direction=[[UISegmentedControl alloc] initWithItems:@[@"Portrait",@"Landscape"]];
    selection=[[UISegmentedControl alloc] initWithItems:@[@"Upper",@"Lower"]];
    mode.selectedSegmentIndex=self.initialMode;
    direction.selectedSegmentIndex=self.initialMode==2 || self.deviceSize.width>self.deviceSize.height;
    selection.selectedSegmentIndex=0;
    for (UISegmentedControl* control in @[mode,direction,selection])
        [control addTarget:self action:@selector(refresh) forControlEvents:UIControlEventValueChanged];
    canvas=[UIView new]; canvas.backgroundColor=UIColor.blackColor;
    upper=[UILabel new]; lower=[UILabel new];
    for (UILabel* label in @[upper,lower]) {
        label.text=label==upper?@"Upper ↘":@"Lower ↘";
        label.backgroundColor=label==upper?UIColor.systemIndigoColor:UIColor.systemTealColor;
        label.textColor=UIColor.whiteColor; label.textAlignment=NSTextAlignmentCenter;
        label.adjustsFontSizeToFitWidth=YES; label.minimumScaleFactor=.25;
        label.layer.borderColor=UIColor.whiteColor.CGColor;
        label.userInteractionEnabled=YES;
        [label addGestureRecognizer:[[UIPanGestureRecognizer alloc] initWithTarget:self action:@selector(drag:)]];
        [label addGestureRecognizer:[[UITapGestureRecognizer alloc] initWithTarget:self action:@selector(selectScreen:)]];
        [canvas addSubview:label];
    }
    hint=[UILabel new]; hint.text=@"Drag to move. Drag ↘ or use the slider to resize.";
    hint.font=[UIFont preferredFontForTextStyle:UIFontTextStyleFootnote];
    hint.textAlignment=NSTextAlignmentCenter; hint.numberOfLines=2; hint.adjustsFontSizeToFitWidth=YES;
    reset=[UIButton buttonWithType:UIButtonTypeSystem]; [reset setTitle:@"Reset" forState:UIControlStateNormal];
    [reset addTarget:self action:@selector(restore) forControlEvents:UIControlEventTouchUpInside];
    sizeSlider=[UISlider new]; sizeSlider.accessibilityLabel=@"Selected screen size";
    [sizeSlider addTarget:self action:@selector(resize) forControlEvents:UIControlEventValueChanged];
    for (UIView* view in @[mode,direction,selection,canvas,hint,reset,sizeSlider]) [self.view addSubview:view];
}
- (NSString*)profile { return CaraScreenKey(mode.selectedSegmentIndex,direction.selectedSegmentIndex!=0); }
- (UIView*)selected { return selection.selectedSegmentIndex?lower:upper; }
- (void)refresh { [self.view setNeedsLayout]; }
- (void)viewDidLayoutSubviews {
    [super viewDidLayoutSubviews];
    CGRect safe=CGRectInset(self.view.safeAreaLayoutGuide.layoutFrame,12,4);
    CGFloat w=safe.size.width,x=safe.origin.x,y=safe.origin.y;
    BOOL compact=safe.size.height<360;
    CGFloat bar=compact?MIN(280,w*.43):w;
    mode.frame=CGRectMake(x,y,bar,32);
    direction.frame=CGRectMake(x,y+40,bar,32);
    hint.frame=CGRectMake(x,y+74,bar,40);
    CGFloat controls=compact?y+118:CGRectGetMaxY(safe)-86;
    selection.frame=CGRectMake(x,controls,bar-70,32);
    reset.frame=CGRectMake(x+bar-65,controls-6,65,44);
    sizeSlider.frame=CGRectMake(x,controls+36,bar,44);
    CGRect available=compact?CGRectMake(x+bar+12,y,w-bar-12,safe.size.height):CGRectMake(x,y+120,w,controls-y-130);
    if (CGRectIsEmpty(available)) return;
    CGSize target=self.deviceSize;
    if (mode.selectedSegmentIndex==2) target=CaraExternalHost?CaraExternalHost.safeAreaLayoutGuide.layoutFrame.size:CGSizeMake(16,9);
    if (target.width<=0 || target.height<=0) return;
    if ((target.width>target.height)!=(direction.selectedSegmentIndex!=0)) target=CGSizeMake(target.height,target.width);
    canvas.frame=CaraAspectFit(target,available);
    id value=drafts[self.profile]?:[NSUserDefaults.standardUserDefaults arrayForKey:self.profile];
    CaraScreenPair pair;
    if (!CaraDecodePair(value,canvas.bounds,pair))
        pair=mode.selectedSegmentIndex==2?CaraDefaultPair(canvas.bounds):self.skinFrames(mode.selectedSegmentIndex,direction.selectedSegmentIndex!=0,canvas.bounds);
    upper.frame=pair.upper; lower.frame=pair.lower;
    [self updateSelection];
}
- (void)updateSelection {
    UIView* item=self.selected;
    upper.layer.borderWidth=item==upper?2:0;
    lower.layer.borderWidth=item==lower?2:0;
    CGFloat ratio=item==upper?400./240:320./240;
    sizeSlider.maximumValue=MIN(canvas.bounds.size.width,canvas.bounds.size.height*ratio);
    sizeSlider.minimumValue=sizeSlider.maximumValue*.15;
    sizeSlider.value=item.bounds.size.width;
}
- (void)selectScreen:(UIGestureRecognizer*)gesture {
    selection.selectedSegmentIndex=gesture.view==lower;
    [self updateSelection];
}
- (void)place:(CGRect)rect {
    UIView* item=self.selected;
    rect.origin.x=MAX(0,MIN(rect.origin.x,canvas.bounds.size.width-rect.size.width));
    rect.origin.y=MAX(0,MIN(rect.origin.y,canvas.bounds.size.height-rect.size.height));
    if (!CGRectIntersectsRect(CGRectInset(rect,.01,.01),item==lower?upper.frame:lower.frame)) {
        item.frame=rect;
        drafts[self.profile]=CaraEncodePair({upper.frame,lower.frame},canvas.bounds);
    }
    [self updateSelection];
}
- (void)resize {
    CGRect r=self.selected.frame;
    CGFloat width=sizeSlider.value,height=width*(self.selected==upper?.6:.75);
    [self place:CGRectMake(CGRectGetMidX(r)-width/2,CGRectGetMidY(r)-height/2,width,height)];
}
- (void)drag:(UIPanGestureRecognizer*)gesture {
    CGPoint d=[gesture translationInView:canvas];
    if (gesture.state==UIGestureRecognizerStateBegan) {
        [self selectScreen:gesture]; original=gesture.view.frame;
        CGPoint p=[gesture locationInView:gesture.view];
        sizing=p.x-d.x>original.size.width*.68 && p.y-d.y>original.size.height*.60;
    }
    if (!sizing) { [self place:CGRectOffset(original,d.x,d.y)]; return; }
    CGFloat ratio=gesture.view==upper?.6:.75;
    CGFloat width=MAX(sizeSlider.minimumValue,MIN(sizeSlider.maximumValue,original.size.width+(d.x+d.y*ratio)/(1+ratio*ratio)));
    [self place:CGRectMake(original.origin.x,original.origin.y,width,width*ratio)];
}
- (void)handleControllerButton:(NSString*)name {
    hint.text=@"A switch screen · D-pad move · L/R size · X mode · Y rotate · Start save · B cancel";
    if ([name isEqual:@"Start"]) { [self save]; return; }
    if ([name isEqual:@"B"]) { [self.navigationController popViewControllerAnimated:YES]; return; }
    if ([name isEqual:@"X"]) mode.selectedSegmentIndex=(mode.selectedSegmentIndex+1)%3;
    else if ([name isEqual:@"Y"]) direction.selectedSegmentIndex=1-direction.selectedSegmentIndex;
    else if ([name isEqual:@"A"]) selection.selectedSegmentIndex=1-selection.selectedSegmentIndex;
    else if ([name isEqual:@"L"] || [name isEqual:@"R"]) {
        sizeSlider.value+=sizeSlider.maximumValue*([name isEqual:@"R"]?.03:-.03);
        [self resize]; return;
    } else {
        CGFloat dx=[name isEqual:@"Left"]?-1:[name isEqual:@"Right"]?1:0;
        CGFloat dy=[name isEqual:@"Up"]?-1:[name isEqual:@"Down"]?1:0;
        if (dx || dy) [self place:CGRectOffset(self.selected.frame,dx*canvas.bounds.size.width*.015,dy*canvas.bounds.size.height*.015)];
        return;
    }
    [self refresh]; [self.view layoutIfNeeded];
}
- (void)restore { drafts[self.profile]=NSNull.null; [self refresh]; }
- (void)save {
    for (NSString* key in drafts) {
        if (drafts[key]==NSNull.null) [NSUserDefaults.standardUserDefaults removeObjectForKey:key];
        else [NSUserDefaults.standardUserDefaults setObject:drafts[key] forKey:key];
    }
    self.saved();
    [self.navigationController popViewControllerAnimated:YES];
}
@end
