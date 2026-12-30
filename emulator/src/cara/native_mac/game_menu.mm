#import <Cocoa/Cocoa.h>
#include "recording.h"
#import "ios/state_preview.h"
#include "desktop_layout.h"

#include <SDL.h>
#include <string>
#include "cara/native_mac/game_menu.h"
#include "core/core.h"
#include "cara/native_mac/mac_preferences_ui.h"

namespace {
std::string requested_rom;
std::string state_prefix;
bool closing_for_open = false;
Cara::NativeGameMenu::StateRequest state_request;
}

@interface CaraGameMenuActions : NSObject
- (void)openROM:(id)sender;
- (void)preferences:(id)sender;
- (void)showGameMode:(id)sender;
- (void)saveState:(id)sender;
- (void)loadState:(id)sender;
- (BOOL)validateMenuItem:(NSMenuItem*)item;
@end

@implementation CaraGameMenuActions
- (void)arrange:(NSMenuItem*)sender {
    using namespace Cara::Desktop;
    switch (sender.tag) {
    case 0: screens.mode = Mode::Stacked; break;
    case 1: screens.mode = Mode::Side; break;
    case 2: screens.mode = Mode::Pip; break;
    case 3: screens.swapped = !screens.swapped; break;
    case 4: screens.percent = 20; break;
    case 5: screens.percent = 26; break;
    case 6: screens.percent = 34; break;
    case 8: screens.fps = !screens.fps; return;
    case 7: screens.x = .98; screens.y = .96; screens.percent = 26; break;
    }
    ++screens.revision;
}
- (void)toggleRecording:(NSMenuItem*)sender {
    Cara::Recording::Toggle();
    sender.title = Cara::Recording::Active() ? @"Stop Recording" : @"Record MP4…";
}
- (void)openROM:(id)sender {
    (void)sender;
    if (Cara::MacUI::HandleStartupOpen()) return;
    if (closing_for_open)
        return;
    const auto path=Cara::MacUI::PickGame();
    if (path.empty()) return;
    // SDL_QUIT follows the normal event-loop shutdown path. Never replace a
    // live Core, cache, queue owner, or GL context from an AppKit callback.
    SDL_Event quit{};
    quit.type = SDL_QUIT;
    if (SDL_PushEvent(&quit) == 1) {
        requested_rom = path;
        closing_for_open = true;
    } else {
        NSAlert* alert = [[NSAlert alloc] init];
        alert.messageText = @"Could not switch games";
        alert.informativeText = @"Close the game window, then open Cara again.";
        [alert runModal];
        [alert release];
    }
}
- (void)preferences:(id)sender { (void)sender; Cara::MacUI::ShowPreferences(); }
- (void)showGameMode:(id)sender {
    (void)sender;
    NSAlert* alert = [[[NSAlert alloc] init] autorelease];
    alert.messageText = @"Game Mode";
    if (@available(macOS 26.0, *)) {
        alert.informativeText = @"Use the green window button to play in full screen. Game Mode starts automatically unless you turned it off. Press Command–Escape and choose Settings, then Game Mode to change it.";
    } else {
        alert.informativeText = @"Use the green window button to play in full screen. Game Mode starts automatically unless you turned it off. Use the Game menu in the macOS menu bar to change it.";
    }
    [alert runModal];
}
- (void)saveState:(id)sender { Cara::NativeGameMenu::RequestState(Cara::NativeGameMenu::StateAction::Save, (unsigned)[sender tag]); }
- (void)loadState:(id)sender { Cara::NativeGameMenu::RequestState(Cara::NativeGameMenu::StateAction::Load, (unsigned)[sender tag]); }
- (BOOL)validateMenuItem:(NSMenuItem*)item {
    if (item.action == @selector(arrange:)) {
        using namespace Cara::Desktop;
        const auto n = item.tag;
        const bool pip = screens.mode == Mode::Pip;
        const bool checked = n < 3 ? n == static_cast<int>(screens.mode) :
            n == 3 ? screens.swapped : n == 8 ? screens.fps :
            n < 7 && screens.percent == (n == 4 ? 20 : n == 5 ? 26 : 34);
        item.state = checked ? NSControlStateValueOn : NSControlStateValueOff;
        return n <= 3 || n == 8 || pip;
    }
    if (item.action == @selector(toggleRecording:)) {
        item.title = Cara::Recording::Active() ? @"Stop Recording" : @"Record MP4…";
        return Cara::Recording::Active() || (Core::System::GetInstance().IsPoweredOn() && !closing_for_open);
    }
    if (item.action == @selector(saveState:) || item.action == @selector(loadState:)) {
        const bool playing=Core::System::GetInstance().IsPoweredOn() && !closing_for_open;
        item.image=nil;
        if (!playing || state_prefix.empty()) return playing;
        const auto file=Cara::NativeGameMenu::StateFile((unsigned)item.tag);
        NSURL* state=[NSURL fileURLWithFileSystemRepresentation:file.c_str() isDirectory:NO relativeToURL:nil];
        if (NSData* jpeg=CaraReadPreview(state,CaraPreviewURL(state))) {
            NSImage* image=[[[NSImage alloc] initWithData:jpeg] autorelease];
            if (image.size.width>0 && image.size.height>0) {
                const CGFloat factor=MIN(68.0/image.size.width,44.0/image.size.height);
                image.size=NSMakeSize(image.size.width*factor,image.size.height*factor);
                item.image=image;
            }
        }
        return YES;
    }
    return YES;
}
@end

namespace Cara::NativeGameMenu {
bool FreshStartRequested() {
    // The ROM chooser can close before SDL has received keyboard events.
    return ([NSEvent modifierFlags] & NSEventModifierFlagShift) != 0;
}
bool RequestState(StateAction action, unsigned slot) {
    if (!Core::System::GetInstance().IsPoweredOn() || closing_for_open || slot < 1 || slot > 10 || action == StateAction::None || state_request.action != StateAction::None) return false;
    state_request = {action, slot};
    return true;
}
StateRequest TakeStateRequest() { auto result = state_request; state_request = {}; return result; }
void StateFailure(const std::string& message) {
    NSAlert* alert = [[[NSAlert alloc] init] autorelease];
    alert.messageText = @"State operation failed";
    alert.informativeText = [NSString stringWithUTF8String:message.c_str()];
    [alert runModal];
}
void ResumePaused() {
    NSAlert* alert = [[[NSAlert alloc] init] autorelease];
    alert.messageText = @"Automatic resume paused";
    alert.informativeText = @"Cara detected repeated exits after restoring this game. It kept the interrupted checkpoints. Your in-game saves and manual save states are untouched.";
    [alert runModal];
}
void Install() {
    NSMenu* main_menu = NSApp.mainMenu;
    if (!main_menu)
        return;
    static CaraGameMenuActions* actions = [[CaraGameMenuActions alloc] init];
    NSMenu* app = [main_menu itemAtIndex:0].submenu;
    if (app && ![app itemWithTag:7101]) {
        NSMenuItem* preferences = [[[NSMenuItem alloc] initWithTitle:@"Settings…" action:@selector(preferences:) keyEquivalent:@","] autorelease];
        preferences.target=actions; preferences.tag=7101;
        [app insertItem:preferences atIndex:MIN((NSInteger)2,app.numberOfItems)];
    }
    if (@available(macOS 14.0, *)) {
        if (app && ![app itemWithTag:7103]) {
            NSMenuItem* game_mode = [[[NSMenuItem alloc] initWithTitle:@"Game Mode…"
                action:@selector(showGameMode:) keyEquivalent:@""] autorelease];
            game_mode.target = actions;
            game_mode.tag = 7103;
            const NSInteger settings_index = [app indexOfItemWithTag:7101];
            [app insertItem:game_mode atIndex:settings_index + 1];
        }
    }
    if ([main_menu itemWithTag:7102]) return;

    NSMenuItem* root = [[NSMenuItem alloc] initWithTitle:@"File" action:nil keyEquivalent:@""];
    NSMenu* file = [[NSMenu alloc] initWithTitle:@"File"];
    NSMenuItem* open = [[NSMenuItem alloc] initWithTitle:@"Open…" action:@selector(openROM:)
                                         keyEquivalent:@"o"];
    open.target = actions;
    [file addItem:open];
    NSMenuItem* record = [file addItemWithTitle:@"Record MP4…" action:@selector(toggleRecording:) keyEquivalent:@"r"];
    record.target = actions;
    record.keyEquivalentModifierMask = NSEventModifierFlagCommand | NSEventModifierFlagShift;
    [file addItem:[NSMenuItem separatorItem]];
    for (int operation = 0; operation < 2; ++operation) {
        NSMenuItem* group = [[[NSMenuItem alloc] initWithTitle:operation ? @"Load State" : @"Save State" action:nil keyEquivalent:@""] autorelease];
        NSMenu* slots = [[[NSMenu alloc] initWithTitle:group.title] autorelease];
        for (unsigned slot = 1; slot <= 10; ++slot) {
            NSMenuItem* item = [[[NSMenuItem alloc] initWithTitle:[NSString stringWithFormat:@"Slot %u", slot] action:operation ? @selector(loadState:) : @selector(saveState:) keyEquivalent:slot == 1 ? (operation ? @"l" : @"s") : @""] autorelease];
            item.target = actions; item.tag = slot;
            item.keyEquivalentModifierMask = NSEventModifierFlagCommand | NSEventModifierFlagShift;
            [slots addItem:item];
        }
        group.submenu = slots; [file addItem:group];
    }
    root.submenu = file; root.tag=7102;
    [main_menu insertItem:root atIndex:MIN((NSInteger)1, main_menu.numberOfItems)];
    NSMenuItem* layout = [main_menu insertItemWithTitle:@"Layout" action:nil keyEquivalent:@"" atIndex:2];
    NSMenu* choices = [[[NSMenu alloc] initWithTitle:@"Layout"] autorelease];
    layout.submenu = choices;
    NSInteger index = 0;
    for (NSString* title in @[@"Stacked", @"Side by Side", @"Picture in Picture (16:9)",
                              @"Swap Screens", @"Small Inset", @"Medium Inset", @"Large Inset",
                              @"Reset Inset Position and Size", @"Show FPS"]) {
        if (index == 3 || index == 4 || index == 8) [choices addItem:[NSMenuItem separatorItem]];
        NSMenuItem* option = [choices addItemWithTitle:title action:@selector(arrange:) keyEquivalent:@""];
        option.tag = index++;
        option.target = actions;
    }
    [choices addItem:[NSMenuItem separatorItem]];
    [choices addItemWithTitle:@"Option-drag the inset to move it" action:nil keyEquivalent:@""];
    [open release];
    [file release];
    [root release];
}

void SetStatePreviews(const std::string& prefix) { state_prefix=prefix; }
std::string StateFile(unsigned slot) {
    if (state_prefix.empty() || !slot || slot>10) return {};
    return state_prefix + (slot<10 ? ".0" : ".") + std::to_string(slot) + ".carastate";
}
std::string TakeRequestedROM() {
    std::string result = std::move(requested_rom);
    requested_rom.clear();
    closing_for_open = false;
    return result;
}
}
