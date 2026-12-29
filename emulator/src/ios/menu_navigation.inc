// SPDX-License-Identifier: GPL-2.0-or-later
// Included by shell_controllers.mm so previews and the app share the same routing.
#import <objc/runtime.h>

static char CaraHandlerKey;
typedef void (^CaraAlertHandler)(UIAlertAction*);
@implementation UIAlertAction (CaraNavigation)
+ (instancetype)cara_actionWithTitle:(NSString*)title style:(UIAlertActionStyle)style handler:(CaraAlertHandler)handler {
    UIAlertAction* item=[self actionWithTitle:title style:style handler:handler];
    CaraAlertHandler callback=handler;
    if (!callback) callback=^(UIAlertAction*) {};
    objc_setAssociatedObject(item,&CaraHandlerKey,callback,OBJC_ASSOCIATION_COPY_NONATOMIC);
    return item;
}
@end

@protocol CaraControllerEditor
- (void)handleControllerButton:(NSString*)button;
@end

static UIView* CaraFindControl(UIView* root,Class type) {
    if (root.hidden || !root.userInteractionEnabled) return nil;
    if ([root isKindOfClass:type]) return root;
    for (UIView* view in root.subviews) {
        UIView* match=CaraFindControl(view,type);
        if (match) return match;
    }
    return nil;
}

static void CaraInvokeBarItem(UIBarButtonItem* item) {
    if (item.enabled && item.action)
        [UIApplication.sharedApplication sendAction:item.action to:item.target from:item forEvent:nil];
}

@implementation CaraMenuNavigation {
    __weak UIViewController* page;
    NSInteger index;
    UIView* ring;
    UILabel* badge;
}
- (void)reset {
    [ring removeFromSuperview];
    [badge removeFromSuperview];
    page=nil;
    index=-1;
}
- (void)highlight:(UIView*)view {
    if (!view) { [ring removeFromSuperview]; return; }
    if (!ring) {
        ring=[UIView new];
        ring.userInteractionEnabled=NO;
        ring.layer.cornerRadius=12;
        ring.layer.borderWidth=3;
        ring.autoresizingMask=UIViewAutoresizingFlexibleWidth|UIViewAutoresizingFlexibleHeight;
    }
    ring.layer.borderColor=UIColor.systemOrangeColor.CGColor;
    ring.frame=CGRectInset(view.bounds,1.5,1.5);
    [view addSubview:ring];
}
- (void)alert:(UIAlertController*)alert button:(NSString*)button step:(NSInteger)step {
    NSMutableArray<UIAlertAction*>* items=[NSMutableArray new];
    UIAlertAction* cancel=nil;
    for (UIAlertAction* item in alert.actions) {
        if (!item.enabled || !objc_getAssociatedObject(item,&CaraHandlerKey)) continue;
        if (item.style==UIAlertActionStyleCancel) cancel=item;
        [items addObject:item];
    }
    NSInteger count=items.count;
    if (!count) return;
    BOOL back=[button isEqual:@"B"];
    if (back && !cancel) return;
    if (back || ([button isEqual:@"A"] && index>=0 && index<count && badge.window)) {
        UIAlertAction* item=back?cancel:items[index];
        CaraAlertHandler handler=objc_getAssociatedObject(item,&CaraHandlerKey);
        [self reset];
        [alert dismissViewControllerAnimated:YES completion:^{ handler(item); }];
        return;
    }
    index=index<0?0:(index+count+step)%count;
    if (!badge) {
        badge=[UILabel new];
        badge.userInteractionEnabled=NO;
        badge.textAlignment=NSTextAlignmentCenter;
        badge.adjustsFontSizeToFitWidth=YES;
        badge.backgroundColor=UIColor.secondarySystemBackgroundColor;
        badge.layer.cornerRadius=12;
        badge.clipsToBounds=YES;
    }
    UIWindow* window=alert.view.window;
    badge.frame=CGRectMake(20,window.safeAreaInsets.top+6,window.bounds.size.width-40,42);
    badge.textColor=items[index].style==UIAlertActionStyleDestructive?UIColor.systemRedColor:UIColor.labelColor;
    badge.text=[NSString stringWithFormat:@"‹  %ld / %ld   A  %@  ›",long(index+1),long(count),items[index].title];
    [window addSubview:badge];
    // A touch dismissal can bypass the controller. Expire the transient label.
    [NSObject cancelPreviousPerformRequestsWithTarget:badge selector:@selector(removeFromSuperview) object:nil];
    [badge performSelector:@selector(removeFromSuperview) withObject:nil afterDelay:3];
}
- (void)press:(NSString*)button from:(UIViewController*)root {
    UIViewController* vc=root;
    while (vc) {
        if (vc.isBeingDismissed || vc.isBeingPresented || vc.transitionCoordinator) return;
        if (vc.presentedViewController) vc=vc.presentedViewController;
        else if ([vc isKindOfClass:UINavigationController.class]) vc=((UINavigationController*)vc).topViewController;
        else break;
    }
    if (!vc.viewIfLoaded.window || [vc isKindOfClass:UIDocumentPickerViewController.class]) return;
    if (page!=vc) { [self reset]; page=vc; }
    if ([vc respondsToSelector:@selector(handleControllerButton:)]) {
        [(id<CaraControllerEditor>)vc handleControllerButton:button];
        return;
    }
    NSInteger dx=[button isEqual:@"Right"]-[button isEqual:@"Left"];
    NSInteger dy=[button isEqual:@"Down"]-[button isEqual:@"Up"];
    NSInteger shoulder=[button isEqual:@"R"]-[button isEqual:@"L"];
    BOOL confirm=[button isEqual:@"A"];
    BOOL back=[button isEqual:@"B"];
    if ([vc isKindOfClass:UIAlertController.class]) {
        [self alert:(UIAlertController*)vc button:button step:dx+dy];
        return;
    }
    if (![NSStringFromClass(vc.class) hasPrefix:@"Cara"] && vc.class!=UIViewController.class) return;
    if ([vc isKindOfClass:CaraLibraryController.class]) {
        CaraLibraryController* library=(id)vc;
        if (back) { if (library.canResume && library.resumeGame) library.resumeGame(); return; }
        if (shoulder) {
            UISegmentedControl* tabs=[library controllerTabs];
            NSInteger count=tabs.numberOfSegments;
            if (!count) return;
            tabs.selectedSegmentIndex=(tabs.selectedSegmentIndex+count+shoulder)%count;
            [tabs sendActionsForControlEvents:UIControlEventValueChanged];
            [self reset]; return;
        }
        if ([button isEqual:@"X"] || [button isEqual:@"Start"] || [button isEqual:@"L3"]) {
            CaraInvokeBarItem(vc.navigationItem.leftBarButtonItem); return;
        }
        if ([button isEqual:@"Y"]) { [library chooseCollection]; [self reset]; return; }
        if ([button isEqual:@"R3"]) { [library toggleControllerSort]; [self reset]; return; }
        if ([button isEqual:@"Select"]) { [library addTapped]; return; }
        UICollectionView* grid=[library controllerGrid];
        [grid layoutIfNeeded];
        NSInteger count=grid.numberOfSections?[grid numberOfItemsInSection:0]:0;
        if (!count) { if (confirm) [library addTapped]; return; }
        UICollectionViewFlowLayout* layout=(id)grid.collectionViewLayout;
        NSInteger columns=MAX(1,floor((grid.bounds.size.width+layout.minimumInteritemSpacing)/(layout.itemSize.width+layout.minimumInteritemSpacing)));
        UIButton* resume=[library controllerContinue];
        if (resume.enabled && ((index==-2 && dy<=0) || (dy<0 && index<columns))) {
            index=-2;
            [self highlight:resume];
            if (confirm) [library openRecent];
            return;
        }
        NSInteger next=index<0?0:index+dx+dy*columns;
        index=MAX(0,MIN(count-1,next));
        NSIndexPath* path=[NSIndexPath indexPathForItem:index inSection:0];
        [grid scrollToItemAtIndexPath:path atScrollPosition:UICollectionViewScrollPositionNone animated:NO];
        [grid layoutIfNeeded];
        [self highlight:[grid cellForItemAtIndexPath:path]];
        if (confirm) [library collectionView:grid didSelectItemAtIndexPath:path];
        return;
    }
    if (back || [button isEqual:@"L3"]) {
        [self reset];
        if (vc.navigationController.viewControllers.count>1) [vc.navigationController popViewControllerAnimated:YES];
        else if ([vc isKindOfClass:CaraSettingsController.class]) [(CaraSettingsController*)vc done];
        else if (vc.navigationItem.leftBarButtonItem) CaraInvokeBarItem(vc.navigationItem.leftBarButtonItem);
        else if (vc.navigationItem.rightBarButtonItem) CaraInvokeBarItem(vc.navigationItem.rightBarButtonItem);
        return;
    }
    if (shoulder && [vc isKindOfClass:CaraSettingsController.class] && ((CaraSettingsController*)vc).categorized) {
        [(CaraSettingsController*)vc stepCategory:shoulder]; [self reset]; return;
    }
    if ([button isEqual:@"X"]) { CaraInvokeBarItem(vc.navigationItem.leftBarButtonItem); return; }
    if ([button isEqual:@"Y"]) { CaraInvokeBarItem(vc.navigationItem.rightBarButtonItem); return; }
    UITableView* table=(id)CaraFindControl(vc.view,UITableView.class);
    NSInteger count=0;
    for (NSInteger section=0;section<table.numberOfSections;++section) count+=[table numberOfRowsInSection:section];
    UIStackView* cards=(id)CaraFindControl(table.tableHeaderView,UIStackView.class);
    NSInteger headerCount=[cards.arrangedSubviews.firstObject isKindOfClass:UIButton.class]?cards.arrangedSubviews.count:0;
    count+=headerCount;
    if (!count) return;
    NSInteger step=(index<headerCount && headerCount && dx)?dx:dy;
    index=index<0?0:MAX(0,MIN(count-1,index+step));
    if (index<headerCount) {
        UIButton* card=(id)cards.arrangedSubviews[index];
        [table setContentOffset:CGPointMake(0,-table.adjustedContentInset.top)];
        [self highlight:card];
        if (confirm && card.enabled) [card sendActionsForControlEvents:UIControlEventTouchUpInside];
        return;
    }
    NSInteger row=index-headerCount, section=0;
    while (row>=[table numberOfRowsInSection:section]) row-=[table numberOfRowsInSection:section++];
    NSIndexPath* path=[NSIndexPath indexPathForRow:row inSection:section];
    [table scrollToRowAtIndexPath:path atScrollPosition:UITableViewScrollPositionNone animated:NO];
    [table layoutIfNeeded];
    UITableViewCell* cell=[table cellForRowAtIndexPath:path];
    [self highlight:cell];
    if (!cell.userInteractionEnabled) return;
    UISwitch* toggle=(id)cell.accessoryView;
    UISlider* slider=(id)CaraFindControl(cell.contentView,UISlider.class);
    if ([toggle isKindOfClass:UISwitch.class] && toggle.enabled && confirm) {
        [toggle setOn:!toggle.on animated:YES];
        [toggle sendActionsForControlEvents:UIControlEventValueChanged];
    } else if (slider.enabled && dx) {
        slider.value+=5*dx;
        [slider sendActionsForControlEvents:UIControlEventValueChanged];
    } else if (confirm && cell.selectionStyle!=UITableViewCellSelectionStyleNone &&
               [table.delegate respondsToSelector:@selector(tableView:didSelectRowAtIndexPath:)]) {
        [table.delegate tableView:table didSelectRowAtIndexPath:path];
    }
    if (confirm || dx) {
        [table layoutIfNeeded];
        [self highlight:[table cellForRowAtIndexPath:path]];
    }
}
@end
