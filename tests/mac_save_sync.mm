// SPDX-License-Identifier: GPL-2.0-or-later
#import "cara/native_mac/mac_save_sync.h"
#import "ios/save_sync.h"
#include <cassert>
#include "ios/instant_resume.h"
#include <cstdlib>
#include <cstdio>

int main() { @autoreleasepool {
    using namespace Cara::MacUI;
    NSURL* temp = [NSURL fileURLWithPath:[NSTemporaryDirectory() stringByAppendingPathComponent:NSUUID.UUID.UUIDString]];
    NSURL* mac = [temp URLByAppendingPathComponent:@"Mac"];
    NSURL* phone = [temp URLByAppendingPathComponent:@"Phone"];
    NSURL* folder = [temp URLByAppendingPathComponent:@"Shared"];
    assert(setenv("CARA_USER_DIR", mac.fileSystemRepresentation, 1) == 0);
    bool enabled = false;
    assert(PrepareSaveSync(enabled) && !enabled);
    NSString* save = @"sdmc/Nintendo 3DS/0000/0000/title/00040000/12340000/data/00000001/save.dat";
    auto put = [&](NSURL* root, NSString* value) {
        NSURL* url = [root URLByAppendingPathComponent:save];
        assert([NSFileManager.defaultManager createDirectoryAtURL:url.URLByDeletingLastPathComponent
            withIntermediateDirectories:YES attributes:nil error:nil]);
        assert([value writeToURL:url atomically:YES encoding:NSUTF8StringEncoding error:nil]);
    };
    auto get = [&](NSURL* root) {
        return [NSString stringWithContentsOfURL:[root URLByAppendingPathComponent:save]
            encoding:NSUTF8StringEncoding error:nil];
    };
    CaraSaveSync* peer = [[CaraSaveSync alloc] initWithRoot:phone folder:folder device:@"Phone"];
    put(phone, @"one");
    assert([peer syncStoppedWithResolution:nil error:nil]);
    CaraSaveSync* connection = [[CaraSaveSync alloc] initWithRoot:mac];
    assert([connection connectFolder:folder error:nil]);
    assert(PrepareSaveSync(enabled) && enabled && [get(mac) isEqual:@"one"]);
    put(mac, @"two");
    assert(CaptureSaveSync());
    put(mac, @"three");
    FinishSaveSync();
    assert([peer syncStoppedWithResolution:nil error:nil] && [get(phone) isEqual:@"three"]);
    // The library can remain open while a second device changes the save.
    CaraSaveSync* watcher = [[CaraSaveSync alloc] initWithRoot:mac];
    NSDate* unchanged = watcher.lastFolderWrite;
    [watcher checkIdleSaves];
    [watcher waitForPendingCaptures];
    assert([watcher.lastFolderWrite isEqual:unchanged]);
    put(phone, @"idle update");
    auto published = [peer syncStoppedWithResolution:nil error:nil];
    assert(published);
    auto heads = [folder URLByAppendingPathComponent:@"Cara Saves/Heads/Phone.json"];
    auto pointer = [NSData dataWithContentsOfURL:heads];
    assert(pointer);
    auto manifest = [[[folder URLByAppendingPathComponent:@"Cara Saves/Snapshots"]
        URLByAppendingPathComponent:published[@"snapshot"]] URLByAppendingPathComponent:@"manifest.json"];
    NSData* valid = [NSData dataWithContentsOfURL:manifest];
    assert(valid && [NSFileManager.defaultManager removeItemAtURL:manifest error:nil]);
    [watcher checkIdleSaves];
    [watcher waitForPendingCaptures];
    assert([get(mac) isEqual:@"three"] && [watcher.phase isEqual:@"error"]);
    assert([valid writeToURL:manifest atomically:YES]);
    [watcher checkIdleSaves];
    [watcher waitForPendingCaptures];
    assert([get(mac) isEqual:@"idle update"]);
    NSDate* imported = [watcher lastImportForTitle:@"0004000012340000"];
    assert(imported && ![watcher lastImportForTitle:@"0004000011111111"]);
    assert([[[[CaraSaveSync alloc] initWithRoot:mac] lastImportForTitle:@"0004000012340000"] isEqual:imported]);
    // Reverting the folder to an older visible snapshot must not roll back the device.
    assert([NSFileManager.defaultManager removeItemAtURL:heads error:nil]);
    [watcher checkIdleSaves];
    [watcher waitForPendingCaptures];
    assert([get(mac) isEqual:@"idle update"] && [watcher.phase isEqual:@"error"]);
    assert([pointer writeToURL:heads atomically:YES]);
    [watcher checkIdleSaves];
    [watcher waitForPendingCaptures];
    assert(![watcher.phase isEqual:@"error"]);
    {
        Cara::iOS::InstantResume recovery;
        auto dir = [temp URLByAppendingPathComponent:@"Instant"];
        recovery.Open(dir.fileSystemRepresentation);
        NSData* bytes = [@"checkpoint" dataUsingEncoding:NSUTF8StringEncoding];
        assert([bytes writeToURL:[dir URLByAppendingPathComponent:@"latest"] atomically:YES]);
        auto load = [](const std::string&) {};
        auto failed = [](const std::exception&) { assert(false); };
        assert(!recovery.Restore(true,load,failed,[](auto&){ return false; }));
        assert(recovery.Restore(true,load,failed,[](auto&){ return true; }));
        recovery.Confirm();
    }
    // A concurrent edit cannot be pulled into a running core or silently published.
    put(phone, @"phone edit");
    assert([peer syncStoppedWithResolution:nil error:nil]);
    put(mac, @"mac edit");
    CaraSaveSync* running = [[CaraSaveSync alloc] initWithRoot:mac];
    [watcher checkIdleSaves];
    [watcher waitForPendingCaptures];
    assert([watcher.phase isEqual:@"conflict"] && [get(mac) isEqual:@"mac edit"]);
    [running captureCommittedSave];
    [running waitForPendingCaptures];
    assert([running.phase isEqual:@"conflict"] && [get(mac) isEqual:@"mac edit"]);
    assert([peer syncStoppedWithResolution:nil error:nil] && [get(phone) isEqual:@"phone edit"]);
    [running disconnect];
    assert(PrepareSaveSync(enabled) && !enabled);
    [NSFileManager.defaultManager removeItemAtURL:temp error:nil];
    puts("PASS Mac bookmark, preflight import, live capture, exit ordering, conflict and disconnect");
} }
