// SPDX-License-Identifier: GPL-2.0-or-later
#import "ios/input_hub.h"
#include "ios/session_overlay.h"
#include <cstdio>
#include <initializer_list>
#include <cstdlib>
#include <cmath>
@interface InputTestDefaults : NSUserDefaults
@property(strong,nonatomic) NSMutableDictionary* values;
@end
@implementation InputTestDefaults
- (instancetype)init { if ((self=[super init])) _values=[NSMutableDictionary new]; return self; }
- (NSDictionary*)dictionaryForKey:(NSString*)key { return self.values[key]; }
- (void)setObject:(id)value forKey:(NSString*)key { self.values[key]=[value copy]; }
- (void)removeObjectForKey:(NSString*)key { [self.values removeObjectForKey:key]; }
@end
static void Check(BOOL ok,NSString* text) { if (!ok) { NSLog(@"FAIL: %@",text); std::exit(1); } }
static void Drain() { [NSRunLoop.currentRunLoop runUntilDate:[NSDate dateWithTimeIntervalSinceNow:.03]]; }
static void WaitFor(BOOL(^condition)(void),NSString* message) {
    NSDate* deadline=[NSDate dateWithTimeIntervalSinceNow:5];
    while (!condition() && deadline.timeIntervalSinceNow>0) Drain();
    Check(condition(),message);
}
int main() { @autoreleasepool {
    InputTestDefaults* defaults=[InputTestDefaults new]; CaraInputHub* hub=[[CaraInputHub alloc] initWithDefaults:defaults];
    __block NSSet* buttons; __block CGPoint circle=CGPointZero,rightValue=CGPointZero; __block BOOL fast=NO;
    hub.inputChanged=^(NSSet* value,CGPoint left,CGPoint right) { buttons=value; circle=left; rightValue=right; };
    hub.commandChanged=^(NSString* command,BOOL down) { if ([command isEqual:@"fastForward"]) fast=down; };
    hub.active=YES;
    [hub handleKeyboardCode:GCKeyCodeKeyJ pressed:YES]; Check([buttons containsObject:@"a"],@"keyboard A press");
    [hub handleKeyboardCode:GCKeyCodeKeyJ pressed:NO]; Check(![buttons containsObject:@"a"],@"keyboard A release");
    [hub handleKeyboardCode:GCKeyCodeKeyW pressed:YES]; [hub handleKeyboardCode:GCKeyCodeKeyD pressed:YES]; Check(circle.x>.7 && circle.y>.7 && std::hypot(circle.x,circle.y)<1.001,@"keyboard diagonal normalized");
    [hub handleKeyboardCode:GCKeyCodeSpacebar pressed:YES]; Check(fast,@"hold fast-forward"); hub.active=NO; Check(!fast && buttons.count==0 && CGPointEqualToPoint(circle,CGPointZero),@"background/menu clears buttons, axes and held commands");
    hub.active=YES;
    __block BOOL captured=NO;
    [hub captureAction:@"a" keyboard:YES completion:^(NSError* error) { Check(!error,@"mapping capture"); captured=YES; }];
    [hub handleKeyboardCode:GCKeyCodeKeyP pressed:YES]; Check(captured && ![buttons containsObject:@"a"],@"captured key quarantined until release");
    [hub handleKeyboardCode:GCKeyCodeKeyP pressed:NO]; [hub handleKeyboardCode:GCKeyCodeKeyP pressed:YES]; Check([buttons containsObject:@"a"],@"custom key mapping used");
    [hub handleKeyboardCode:GCKeyCodeKeyP pressed:NO]; [hub handleKeyboardCode:GCKeyCodeKeyJ pressed:YES]; Check(![buttons containsObject:@"a"],@"old mapping replaced"); [hub handleKeyboardCode:GCKeyCodeKeyJ pressed:NO];
    [hub resetMappings:YES]; [hub handleKeyboardCode:GCKeyCodeKeyJ pressed:YES]; Check([buttons containsObject:@"a"],@"default mapping restored"); [hub handleKeyboardCode:GCKeyCodeKeyJ pressed:NO];
    GCController* controller=[GCController controllerWithExtendedGamepad]; [hub useController:controller];
    Check(hub.controllerConnected && hub.controllerHasCirclePad,@"extended controller availability");
    // Snapshot setters update values but do not promise hardware callbacks.
    // Inject the public profile event after writing the native synthetic value.
    const auto event=[&](GCControllerElement* element) { if (controller.extendedGamepad.valueChangedHandler) controller.extendedGamepad.valueChangedHandler(controller.extendedGamepad,element); Drain(); };
    auto* pad=controller.extendedGamepad;
    NSMutableArray* navigation=[NSMutableArray new];
    hub.navigationPressed=^(NSString* button) { [navigation addObject:button]; };
    [pad.buttonA setValue:1]; event(pad.buttonA);
    hub.active=NO; event(pad.buttonA);
    Check(!navigation.count,@"held gameplay press cannot confirm menu item");
    [pad.buttonA setValue:0]; event(pad.buttonA);
    [pad.buttonA setValue:1]; event(pad.buttonA); event(pad.buttonA);
    Check(navigation.count==1 && [navigation.firstObject isEqual:@"A"] && !buttons.count,@"one physical menu edge with no gameplay");
    hub.active=YES; event(pad.buttonA);
    Check(!buttons.count,@"held confirm cannot leak into play");
    [pad.buttonA setValue:0]; event(pad.buttonA);
    hub.active=NO;
    for (float value : { .9f, .55f, .85f, 0.f, .9f, 0.f }) {
        [pad.leftThumbstick.xAxis setValue:value]; event(pad.leftThumbstick);
    }
    Check([navigation isEqual:@[@"A",@"Right",@"Right"]],@"stick hysteresis and neutral rearm");
    hub.navigationPressed=nil;
    hub.active=YES;
    [pad.rightThumbstick.xAxis setValue:1];
    WaitFor(^BOOL { return pad.rightThumbstick.xAxis.value>.9; },@"right stick moved");
    event(pad.rightThumbstick);
    Check(rightValue.x>.9 && !hub.stylusVisible,@"default C-stick");
    hub.stylusEnabled=YES;
    if (pad.rightThumbstickButton) {
        Check(hub.controllerHasStylus && hub.stylusMoving,@"stylus animation starts with stick motion");
        [hub advanceStylus:.04];
        Check(hub.stylusPosition.x>160 && rightValue.x==0 && hub.touchPoint.x<0,@"cursor moves without touch");
        [pad.rightThumbstickButton setValue:1];
        WaitFor(^BOOL { return pad.rightThumbstickButton.isPressed; },@"R3 down");
        event(pad.rightThumbstickButton);
        Check(hub.touchPoint.x>160,@"R3 touches");
        for (int i=0;i<20;i++) [hub advanceStylus:.04];
        Check(hub.touchPoint.x==319 && !hub.stylusMoving,@"drag stops animation at right edge");
        [hub updateSurface:@"finger" buttons:[NSSet set] circle:CGPointZero cstick:CGPointZero touch:CGPointMake(9,9)];
        Check(hub.touchPoint.x==9,@"finger takes priority");
        [hub clearSurfaces];
        hub.active=NO; hub.active=YES;
        Check(hub.touchPoint.x<0 && !hub.stylusMoving,@"held R3 and stick suppressed after pause");
        [pad.rightThumbstickButton setValue:0];
        event(pad.rightThumbstickButton);
    } else Check(rightValue.x>.9,@"controller without R3 keeps C-stick");
    hub.stylusEnabled=NO;
    [pad.rightThumbstick.xAxis setValue:0];
    event(pad.rightThumbstick);
    [controller.extendedGamepad.buttonA setValue:1]; WaitFor(^BOOL { return controller.extendedGamepad.buttonA.isPressed; },@"snapshot press value arrives"); event(controller.extendedGamepad.buttonA); Check([buttons containsObject:@"a"],@"native GameController snapshot button routed");
    [controller.extendedGamepad.buttonA setValue:0]; WaitFor(^BOOL { return !controller.extendedGamepad.buttonA.isPressed; },@"snapshot release value arrives"); event(controller.extendedGamepad.buttonA); Check(![buttons containsObject:@"a"],@"native GameController snapshot release routed");
    [controller.extendedGamepad.leftThumbstick.xAxis setValue:.8]; WaitFor(^BOOL { return controller.extendedGamepad.leftThumbstick.xAxis.value>.79; },@"snapshot axis value arrives"); event(controller.extendedGamepad.leftThumbstick.xAxis); Check(circle.x>.7 && circle.y==0,@"native controller analog and deadzone");
    [controller.extendedGamepad.buttonA setValue:1]; WaitFor(^BOOL { return controller.extendedGamepad.buttonA.isPressed; },@"snapshot reconnect press value arrives"); event(controller.extendedGamepad.buttonA);
    [NSNotificationCenter.defaultCenter postNotificationName:GCKeyboardDidConnectNotification object:nil]; Check([buttons containsObject:@"a"],@"unrelated device notifications retain an explicitly selected snapshot");
    [hub updateSurface:@"skin" buttons:[NSSet setWithObjects:@"a",@"b",nil]
                 circle:CGPointZero cstick:CGPointZero touch:CGPointMake(160,120)];
    Check([buttons containsObject:@"b"] && CGPointEqualToPoint(hub.touchPoint,CGPointMake(160,120)),@"touch merges with controller");
    [hub clearSurfaces];
    Check([buttons containsObject:@"a"] && ![buttons containsObject:@"b"] && hub.touchPoint.x<0,@"skin swap clears only touch");
    hub.active=NO; hub.active=YES;
    Check(buttons.count==0 && CGPointEqualToPoint(circle,CGPointZero),@"held inputs stay neutral after background and menu resume");
    [controller.extendedGamepad.buttonA setValue:0];
    WaitFor(^BOOL { return !controller.extendedGamepad.buttonA.isPressed; },@"held button released");
    event(controller.extendedGamepad.buttonA);
    [controller.extendedGamepad.leftThumbstick.xAxis setValue:0];
    WaitFor(^BOOL { return controller.extendedGamepad.leftThumbstick.xAxis.value==0; },@"held stick returned to center");
    event(controller.extendedGamepad.leftThumbstick.xAxis);
    [controller.extendedGamepad.buttonA setValue:1];
    WaitFor(^BOOL { return controller.extendedGamepad.buttonA.isPressed; },@"fresh press after resume");
    event(controller.extendedGamepad.buttonA);
    Check([buttons containsObject:@"a"],@"fresh press activates after resume");
    [hub useController:nil]; Check(![buttons containsObject:@"a"] && CGPointEqualToPoint(circle,CGPointZero),@"controller removal clears held buttons and axes");
    Check(!hub.controllerConnected,@"disconnect clears controller availability");
    [hub useController:controller];
    Check(hub.controllerConnected && ![buttons containsObject:@"a"],@"reconnecting a held controller does not press a guest button");
    [hub useController:nil];
    // Menu callback can synchronously deactivate the hub; stale commands must
    // not re-enable held fast-forward after that nested reset.
    __weak CaraInputHub* weakHub=hub;
    hub.commandChanged=^(NSString* command,BOOL down) { if ([command isEqual:@"menu"] && down) weakHub.active=NO; if ([command isEqual:@"fastForward"]) fast=down; };
    [hub handleKeyboardCode:GCKeyCodeSpacebar pressed:YES]; [hub handleKeyboardCode:GCKeyCodeF1 pressed:YES]; Check(!hub.active && !fast && buttons.count==0,@"reentrant menu action leaves no stuck input");
    hub.active=YES;
    [hub handleKeyboardCode:GCKeyCodeKeyJ pressed:YES];
    [hub updateSurface:@"actions" buttons:[NSSet setWithObject:@"a"] circle:CGPointMake(.8,0) cstick:CGPointZero touch:CGPointMake(-1,-1)];
    [hub updateSurface:@"skin" buttons:[NSSet setWithObject:@"b"] circle:CGPointZero cstick:CGPointMake(0,.5) touch:CGPointMake(123,99)];
    Check([buttons containsObject:@"a"] && [buttons containsObject:@"b"] && circle.x==.8 && hub.touchPoint.x==123,@"independent surfaces merge with keyboard");
    [hub clearSurfaces]; Check([buttons containsObject:@"a"] && ![buttons containsObject:@"b"] && hub.touchPoint.x<0,@"surface release retains hardware owner");
    [hub handleKeyboardCode:GCKeyCodeKeyJ pressed:NO];
    [hub updateSurface:@"actions" buttons:[NSSet setWithObject:@"b"] circle:CGPointMake(.8,0) cstick:CGPointZero touch:CGPointMake(-1,-1)];
    hub.active=NO; Check(buttons.count==0 && CGPointEqualToPoint(circle,CGPointZero),@"pause clears surfaces");
    hub.active=YES; Check(buttons.count==0,@"resume cannot revive surfaces");
    // A room keeps the guest running under overlays, never the game controls.
    const auto onlineMenu=Cara::OverlayPolicy(true,false,true,false,true);
    Check(!onlineMenu.pause_guest && !onlineMenu.accept_game_input,@"online menu runs guest but owns input");
    [hub handleKeyboardCode:GCKeyCodeKeyJ pressed:YES];
    Check([buttons containsObject:@"a"],@"keyboard held before online menu");
    hub.active=onlineMenu.accept_game_input; [hub clearSurfaces];
    Check(buttons.count==0,@"online menu cannot restore hardware holds through surface reset");
    const auto onlineLibrary=Cara::OverlayPolicy(true,true,false,false,true);
    Check(!onlineLibrary.pause_guest && !onlineLibrary.accept_game_input,@"online library owns input without stopping guest");
    const auto background=Cara::OverlayPolicy(true,false,true,true,true);
    Check(background.pause_guest && !background.accept_game_input,@"background always stops guest and input");
    const auto offlineReturn=Cara::OverlayPolicy(true,false,true,false,false);
    Check(offlineReturn.pause_guest && !offlineReturn.accept_game_input,@"disconnected foreground remains paused under menu");
    const auto libraryReturn=Cara::OverlayPolicy(true,true,false,false,false);
    Check(libraryReturn.pause_guest && !libraryReturn.accept_game_input,@"disconnected foreground remains paused under library");
    const auto closed=Cara::OverlayPolicy(true,false,false,false,false);
    Check(!closed.pause_guest && closed.accept_game_input,@"closing overlay resumes normal game controls");
    puts("PASS: keyboard/controller input, analog deadzone, mappings, capture quarantine, held commands, lifecycle reset, merged touch surfaces and reentrant menu (native synthetic GameController; no physical controller claim)");
} }
