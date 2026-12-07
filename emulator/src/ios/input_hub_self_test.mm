// SPDX-License-Identifier: GPL-2.0-or-later
#import "ios/input_hub.h"
#include <cstdio>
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
    __block NSSet* buttons; __block CGPoint circle=CGPointZero; __block BOOL fast=NO;
    hub.inputChanged=^(NSSet* value,CGPoint left,CGPoint right) { buttons=value; circle=left; };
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
    puts("PASS: keyboard/controller input, analog deadzone, mappings, capture quarantine, held commands, lifecycle reset and reentrant menu (native synthetic GameController; no physical controller claim)");
} }
