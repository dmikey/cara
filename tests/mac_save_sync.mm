// SPDX-License-Identifier: GPL-2.0-or-later
#import "cara/native_mac/mac_save_sync.h"
#import "ios/save_sync.h"
#include <cassert>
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
    // A concurrent edit cannot be pulled into a running core or silently published.
    put(phone, @"phone edit");
    assert([peer syncStoppedWithResolution:nil error:nil]);
    put(mac, @"mac edit");
    CaraSaveSync* running = [[CaraSaveSync alloc] initWithRoot:mac];
    [running captureCommittedSave];
    [running waitForPendingCaptures];
    assert([running.phase isEqual:@"conflict"] && [get(mac) isEqual:@"mac edit"]);
    assert([peer syncStoppedWithResolution:nil error:nil] && [get(phone) isEqual:@"phone edit"]);
    [running disconnect];
    assert(PrepareSaveSync(enabled) && !enabled);
    [NSFileManager.defaultManager removeItemAtURL:temp error:nil];
    puts("PASS Mac bookmark, preflight import, live capture, exit ordering, conflict and disconnect");
} }
