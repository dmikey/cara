// SPDX-License-Identifier: GPL-2.0-or-later
// Included within EmulatorController. All preference access stays on the UI thread.
- (void)refreshHandheldOptions {
    NSUserDefaults* d=NSUserDefaults.standardUserDefaults;
    NSInteger speed=[d integerForKey:@"fastForwardPercent"];
    fastForwardPercent=(speed==125 || speed==150 || speed==200)?unsigned(speed):0;
    NSInteger mib=[d integerForKey:@"rewindBudgetMiB"];
    rewindBudgetMiB=(mib==128 || mib==256 || mib==512)?unsigned(mib):0;
    hapticStrength=[d integerForKey:@"touchHaptics"];
    for (UISwipeGestureRecognizer* swipe in handheldSwipes)
        swipe.enabled=[d integerForKey:swipe.name]!=0;
}
- (void)installHandheldOptions {
    NSMutableArray* swipes=[NSMutableArray array];
    for (NSString* key in @[@"swipeUpAction",@"swipeDownAction"]) {
        UISwipeGestureRecognizer* swipe=[[UISwipeGestureRecognizer alloc] initWithTarget:self action:@selector(handheldSwipe:)];
        swipe.direction=[key isEqual:@"swipeUpAction"]?UISwipeGestureRecognizerDirectionUp:UISwipeGestureRecognizerDirectionDown;
        swipe.name=key;
        swipe.numberOfTouchesRequired=2;
        swipe.cancelsTouchesInView=NO;
        swipe.delaysTouchesEnded=NO;
        swipe.allowedTouchTypes=@[@(UITouchTypeDirect)];
        [self.view addGestureRecognizer:swipe];
        [swipes addObject:swipe];
    }
    handheldSwipes=swipes;
    [self refreshHandheldOptions];
}
- (void)handheldImpact {
    if (!hapticStrength || !gameLoaded || menuVisible) return;
    UIImpactFeedbackStyle style=hapticStrength==1?UIImpactFeedbackStyleLight:
        hapticStrength==2?UIImpactFeedbackStyleMedium:UIImpactFeedbackStyleHeavy;
    [[[UIImpactFeedbackGenerator alloc] initWithStyle:style] impactOccurred];
}
- (void)touchFeedback:(NSSet*)buttons actions:(BOOL)actions {
    if (!hapticStrength) return;
    NSSet* old=actions?previousActionButtons:previousSkinButtons;
    if (buttons.count && (!old || ![buttons isSubsetOfSet:old])) [self handheldImpact];
    if (actions) previousActionButtons=[buttons copy];
    else previousSkinButtons=[buttons copy];
}
- (void)rewindOnce {
    if (gameLoaded && !stop && !multiplayerSession.load() && rewindBudgetMiB.load() && CaraRequestRewind())
        [self resetSkinInput];
}
- (void)handheldSwipe:(UISwipeGestureRecognizer*)swipe {
    if (!running || !gameLoaded || menuVisible || self.presentedViewController || stop) return;
    switch ([NSUserDefaults.standardUserDefaults integerForKey:swipe.name]) {
        case 1: [self showMenu]; break;
        case 2: [self toggleFastForward]; break;
        case 3: [self rewindOnce]; break;
    }
}
- (NSArray*)handheldRows {
    __weak EmulatorController* owner=self;
    NSUserDefaults* defaults=NSUserDefaults.standardUserDefaults;
    NSMutableArray* rows=[NSMutableArray array];
    auto choice=^(NSString* title, NSString* symbol, NSString* key, NSArray* labels, NSArray* values, NSString* hint) {
        NSUInteger current=[values indexOfObject:@([defaults integerForKey:key])];
        if (current==NSNotFound) current=0;
        [rows addObject:@{@"title":title,@"symbol":symbol,@"subtitle":labels[current],@"keepOpen":@YES,@"action":^{
            CaraSettingsController* picker=[CaraSettingsController new];
            picker.title=title; picker.usesLibraryAppearance=YES;
            __weak CaraSettingsController* weakPicker=picker;
            NSMutableArray* choices=[NSMutableArray array];
            for (NSUInteger i=0;i<labels.count;++i) {
                [choices addObject:@{@"title":labels[i],@"symbol":symbol,@"selected":@(i==current),@"keepOpen":@YES,@"action":^{
                    [defaults setObject:values[i] forKey:key];
                    [owner refreshHandheldOptions];
                    [owner updateSyncFeedback];
                    [weakPicker.navigationController popViewControllerAnimated:YES];
                }}];
            }
            picker.sections=@[@{@"rows":choices,@"footer":hint}];
            UINavigationController* nav=(UINavigationController*)owner.presentedViewController;
            if ([nav isKindOfClass:UINavigationController.class]) {
                picker.finished=^{ [owner resumeFromMenu]; };
                [nav pushViewController:picker animated:YES];
            }
        }}];
    };
    choice(@"Performance profile",@"speedometer",@"handheldPower",
        @[@"Balanced",@"Battery Saver",@"Maximum Performance"],@[@0,@1,@2],
        @"Applies when you open a game. Balanced uses your usual settings. Battery Saver requests 30 screen updates per second with adaptive frame skip. Maximum Performance gives the emulator higher scheduling priority. Game speed stays the same.");
    choice(@"Fast Forward speed",@"forward.fill",@"fastForwardPercent",
        @[@"Unlimited",@"1.25×",@"1.5×",@"2×"],@[@0,@125,@150,@200],
        @"The speed you reach depends on the game and device.");
    choice(@"Rewind memory",@"gobackward",@"rewindBudgetMiB",
        @[@"Off",@"128 MB",@"256 MB",@"512 MB"],@[@0,@128,@256,@512],
        @"Use Rewind in the game menu to step back. Saving snapshots can briefly pause play. Temporary workspace uses additional memory. Unavailable in multiplayer.");
    choice(@"Button feedback",@"hand.tap",@"touchHaptics",
        @[@"Off",@"Light",@"Medium",@"Strong"],@[@0,@1,@2,@3],
        @"Feel a tap when you press an on-screen button on devices with haptics.");
    for (NSString* key in @[@"swipeUpAction",@"swipeDownAction"])
        choice([key isEqual:@"swipeUpAction"]?@"Two-finger swipe up":@"Two-finger swipe down",
            @"hand.draw",key,@[@"Off",@"Open menu",@"Toggle Fast Forward",@"Rewind"],@[@0,@1,@2,@3],
            @"Fast Forward requires a speed limit. Turn on Rewind memory before using Rewind.");
    return rows;
}
