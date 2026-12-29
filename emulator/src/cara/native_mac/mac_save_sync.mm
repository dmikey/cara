// SPDX-License-Identifier: GPL-2.0-or-later
#import <AppKit/AppKit.h>
#import "cara/native_mac/mac_save_sync.h"
#import "ios/save_sync.h"
#include <cstdlib>
#include <cstdio>

namespace {
CaraSaveSync* channel;
CaraSaveSync* idle;
NSTimer* watch;
NSURL* Root() {
    const char* path = std::getenv("CARA_USER_DIR");
    if (!path || path[0] != '/') return nil;
    return [NSURL fileURLWithFileSystemRepresentation:path isDirectory:YES relativeToURL:nil];
}
void Notice(NSString* title, NSString* detail) {
    NSAlert* alert = [NSAlert new];
    alert.messageText = title;
    alert.informativeText = detail;
    [alert runModal];
}

// Only called from the library or before the core is loaded.
bool Reconcile(CaraSaveSync* sync) {
    NSError* error = nil;
    NSDictionary* result = [sync syncStoppedWithResolution:nil error:&error];
    if ([result[@"conflict"] boolValue]) {
        NSAlert* alert = [NSAlert new];
        alert.messageText = @"Save conflict";
        alert.informativeText = @"Cancel to keep both versions untouched. Choosing a version replaces the entire in-game save set across all games. Replaced local saves are backed up in SaveBackups.";
        [alert addButtonWithTitle:@"Cancel"];
        [alert addButtonWithTitle:@"Use Selected Version"];
        NSPopUpButton* versions = [[NSPopUpButton alloc] initWithFrame:NSMakeRect(0,0,360,28)];
        [versions addItemWithTitle:@"This Mac"];
        versions.lastItem.representedObject = @"local";
        for (NSDictionary* item in result[@"versions"]) {
            NSNumber* timestamp = item[@"created"];
            NSString* date = [timestamp isKindOfClass:NSNumber.class] ?
                [NSDateFormatter localizedStringFromDate:[NSDate dateWithTimeIntervalSince1970:timestamp.doubleValue]
                    dateStyle:NSDateFormatterShortStyle timeStyle:NSDateFormatterMediumStyle] : @"Unknown date";
            [versions addItemWithTitle:[NSString stringWithFormat:@"Folder %ld · %@", (long)versions.numberOfItems, date]];
            versions.lastItem.representedObject = item[@"id"];
        }
        alert.accessoryView = versions;
        if ([alert runModal] != NSAlertSecondButtonReturn) return false;
        result = [sync syncStoppedWithResolution:versions.selectedItem.representedObject error:&error];
    }
    if (!result || [result[@"conflict"] boolValue]) {
        Notice(@"Save sync stopped", error.localizedDescription ?: sync.detail);
        return false;
    }
    return true;
}
}

namespace Cara::MacUI {
void StartLibrarySaveSync() {
    NSURL* root = Root();
    if (watch || !root || ![NSFileManager.defaultManager fileExistsAtPath:
            [root URLByAppendingPathComponent:@"save-sync.json"].path]) return;
    idle = [[CaraSaveSync alloc] initWithRoot:root];
    if (!idle.enabled) { idle = nil; return; }
    watch = [NSTimer scheduledTimerWithTimeInterval:15 repeats:YES block:^(NSTimer*) {
        if (!NSApp.modalWindow && NSApp.active) [idle checkIdleSaves];
    }];
    [idle checkIdleSaves];
}

void StopLibrarySaveSync() {
    [watch invalidate];
    watch = nil;
    [idle waitForPendingCaptures];
    idle = nil;
}

void ShowSaveSync() {
    StopLibrarySaveSync();
    struct ResumeWatch { ~ResumeWatch() { StartLibrarySaveSync(); } } resume;
    @autoreleasepool {
        CaraSaveSync* sync = [[CaraSaveSync alloc] initWithRoot:Root()];
        NSAlert* alert = [NSAlert new];
        alert.messageText = @"In-game save sync";
        alert.informativeText = sync.enabled ?
            @"Sync in the library, before play, after saves and on clean exit. Instant Resume is skipped while connected. Disconnect keeps local files." :
            @"Select the same folder as on iPhone or iPad, above Cara Saves. Use one device at a time and wait for uploads. Save states stay local.";
        [alert addButtonWithTitle:sync.enabled ? @"Sync Now" : @"Choose Folder…"];
        [alert addButtonWithTitle:@"Cancel"];
        if (sync.enabled) [alert addButtonWithTitle:@"Disconnect"];
        const auto choice = [alert runModal];
        if (choice == NSAlertThirdButtonReturn) { [sync disconnect]; return; }
        if (choice != NSAlertFirstButtonReturn) return;
        if (!sync.enabled) {
            NSOpenPanel* panel = NSOpenPanel.openPanel;
            panel.canChooseDirectories = YES;
            panel.canChooseFiles = NO;
            panel.canCreateDirectories = YES;
            if ([panel runModal] != NSModalResponseOK) return;
            NSString* folder = panel.URL.URLByResolvingSymlinksInPath.path;
            NSString* root = Root().URLByResolvingSymlinksInPath.path;
            if ([folder isEqual:root] || [folder hasPrefix:[root stringByAppendingString:@"/"]] ||
                [folder.lastPathComponent caseInsensitiveCompare:@"Cara Saves"] == NSOrderedSame) {
                Notice(@"Choose a separate folder", @"Select the parent of Cara Saves outside the Cara data directory.");
                return;
            }
            NSError* error = nil;
            if (![sync connectFolder:panel.URL error:&error]) {
                Notice(@"Cannot connect", error.localizedDescription);
                return;
            }
        }
        if (Reconcile(sync)) Notice(sync.status, sync.detail);
    }
}

bool PrepareSaveSync(bool& enabled) {
    @autoreleasepool {
        enabled = false;
        NSURL* root = Root();
        if (!root || ![NSFileManager.defaultManager fileExistsAtPath:
                [root URLByAppendingPathComponent:@"save-sync.json"].path]) return true;
        channel = [[CaraSaveSync alloc] initWithRoot:root];
        enabled = channel.enabled;
        return !enabled || Reconcile(channel);
    }
}

bool CaptureSaveSync() {
    @autoreleasepool {
        if (channel.busy) return false;
        if (std::fflush(nullptr) != 0) return false;
        [channel captureCommittedSave];
        return true;
    }
}

void FinishSaveSync() {
    @autoreleasepool {
        // Queue the final checkpoint after all live captures. Never restore on exit.
        [channel captureCommittedSave];
        [channel waitForPendingCaptures];
        if ([channel.phase isEqual:@"error"] || [channel.phase isEqual:@"conflict"])
            Notice(@"Local saves kept", [@"Open Save Sync in the library before playing on another device.\n\n" stringByAppendingString:channel.detail]);
        channel = nil;
    }
}
}
