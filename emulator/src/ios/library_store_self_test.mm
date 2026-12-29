// SPDX-License-Identifier: GPL-2.0-or-later
#import "ios/library_store.h"
#include <cstdio>
#include <cstdlib>

@interface TestLibraryDefaults : NSUserDefaults
@property(strong,nonatomic) NSMutableDictionary* values;
@end
@implementation TestLibraryDefaults
- (instancetype)init { if ((self=[super init])) _values=[NSMutableDictionary new]; return self; }
- (id)objectForKey:(NSString*)key { return self.values[key]; }
- (NSData*)dataForKey:(NSString*)key { return self.values[key]; }
- (NSDictionary*)dictionaryForKey:(NSString*)key { return self.values[key]; }
- (NSArray*)arrayForKey:(NSString*)key { return self.values[key]; }
- (void)setObject:(id)value forKey:(NSString*)key { self.values[key]=value; }
- (void)removeObjectForKey:(NSString*)key { [self.values removeObjectForKey:key]; }
@end
static void Check(BOOL ok,NSString* message) { if (!ok) { NSLog(@"FAIL: %@",message); std::exit(1); } }
static void Put(NSURL* file) { [NSFileManager.defaultManager createDirectoryAtURL:file.URLByDeletingLastPathComponent withIntermediateDirectories:YES attributes:nil error:nil]; Check([[@"fixture" dataUsingEncoding:NSUTF8StringEncoding] writeToURL:file atomically:YES],@"write fixture"); }
static NSArray* Scan(CaraLibraryStore* store) {
    __block NSArray* result=nil;
    [store scan:^(NSArray* games,NSString* error) { result=games; }];
    const auto deadline=[NSDate dateWithTimeIntervalSinceNow:10];
    while (!result && [deadline timeIntervalSinceNow]>0) [NSRunLoop.currentRunLoop runUntilDate:[NSDate dateWithTimeIntervalSinceNow:.02]];
    Check(result!=nil,@"bounded scan completion"); return result;
}
int main() { @autoreleasepool {
    NSURL* root=[NSURL fileURLWithPath:[NSTemporaryDirectory() stringByAppendingPathComponent:NSUUID.UUID.UUIDString] isDirectory:YES];
    NSURL* docs=[root URLByAppendingPathComponent:@"Documents"], *external=[root URLByAppendingPathComponent:@"External"];
    TestLibraryDefaults* defaults=[TestLibraryDefaults new];
    CaraLibraryStore* store=[[CaraLibraryStore alloc] initWithDocuments:docs defaults:defaults];
    Check([NSFileManager.defaultManager fileExistsAtPath:store.defaultFolder.path],@"default Roms created");
    NSURL* localMetadataURL=[docs URLByAppendingPathComponent:@"legacy.3ds"];
    Put(localMetadataURL);
    [defaults setObject:@{localMetadataURL.URLByStandardizingPath.path:@{@"displayTitle":@"Old name"}} forKey:@"libraryMetadata"];
    Check([[store displayTitleOverrideForGame:localMetadataURL] isEqual:@"Old name"],@"legacy title");
    [store setMetadata:@{@"checkedTitleID":@"0004000000055F00"} forGame:localMetadataURL];
    [store setDisplayTitle:nil forGame:localMetadataURL];
    NSURL* moved=[root URLByAppendingPathComponent:@"Replacement/Documents"];
    CaraLibraryStore* fresh=[[CaraLibraryStore alloc] initWithDocuments:moved defaults:defaults];
    NSURL* relocated=[moved URLByAppendingPathComponent:@"legacy.3ds"];
    Check([[fresh metadataForGame:relocated][@"checkedTitleID"] isEqual:@"0004000000055F00"] &&
          ![fresh displayTitleOverrideForGame:relocated],@"identification survives container changes and renaming");
    Check(![fresh metadataForGame:[external URLByAppendingPathComponent:@"legacy.3ds"]].count,@"external file isolated");
    Put([store.defaultFolder URLByAppendingPathComponent:@"Nested/Second.CCI"]);
    Put([store.defaultFolder URLByAppendingPathComponent:@"Third.3dsx"]);
    Put([store.defaultFolder URLByAppendingPathComponent:@"notes.txt"]);
    Put([docs URLByAppendingPathComponent:@"cara/cache/not-a-game.elf"]);
    Put([store.defaultFolder URLByAppendingPathComponent:@".hidden.3ds"]);
    Check(Scan(store).count==3,@"recursive Roms and legacy root; hidden and unrelated paths excluded");
    Put([external URLByAppendingPathComponent:@"Fourth.cxi"]);
    NSError* error=nil; Check([store chooseFolder:external error:&error],error.description?:@"choose folder");
    Check(store.hasCustomFolder && Scan(store).count==4,@"external folder augments local collection");
    store=[[CaraLibraryStore alloc] initWithDocuments:docs defaults:defaults];
    Check(store.hasCustomFolder && Scan(store).count==4,@"folder bookmark survives store relaunch");
    NSURL* opened=[root URLByAppendingPathComponent:@"Elsewhere/Opened.3ds.ZIP"]; Put(opened);
    Check([CaraLibraryStore isGameURL:opened],@"accept ZIP ROM from Files regardless of extension case");
    Check([store rememberGame:opened error:&error],@"remember ZIP opened outside folder");
    Check([store rememberGame:opened error:&error],@"remember duplicate");
    Check(Scan(store).count==5 && [[defaults arrayForKey:@"libraryGameBookmarks"] count]==1,@"deduplicated collection and records");
    Check(![store rememberGame:[NSURL fileURLWithPath:@"/private/tmp/not-a-rom.txt"] error:&error],@"reject unrelated extension");
    CaraLibraryGame* archive=nil;
    for (CaraLibraryGame* game in Scan(store)) {
        if ([game.url.lastPathComponent isEqual:opened.lastPathComponent]) archive=game;
    }
    Check([archive.url.URLByStandardizingPath isEqual:opened.URLByStandardizingPath],@"library retains the original ZIP URL");
    [store useDefaultFolder]; Check(!store.hasCustomFolder && Scan(store).count==4,@"return to default keeps local and explicitly opened games");
    Check([NSFileManager.defaultManager fileExistsAtPath:[external URLByAppendingPathComponent:@"Fourth.cxi"].path],@"changing folder never deletes/moves game");
    NSURL* local=[store.defaultFolder URLByAppendingPathComponent:@"Third.3dsx"];
    [store setFavorite:YES game:local]; [store recordPlayed:local];
    Check([[store metadataForGame:local][@"favorite"] boolValue] && [store metadataForGame:local][@"lastPlayed"],@"real per-game favorite and recent metadata");
    [store trackPlayingGame:local uptime:100];
    [store trackPlayingGame:local uptime:105];
    [store trackPlayingGame:local uptime:105];
    [store trackPlayingGame:nil uptime:112];
    [store trackPlayingGame:local uptime:172];
    [store trackPlayingGame:nil uptime:180];
    Check([[store metadataForGame:local][@"playSeconds"] doubleValue]==20,@"elapsed active time excludes pause and repeated heartbeat");
    NSDictionary* valid=@{@"compatible":@YES,@"filename":@"1",@"date":[NSDate dateWithTimeIntervalSince1970:3],@"preview":@"paired"};
    NSDictionary* stale=@{@"compatible":@YES,@"filename":@"2",@"date":[NSDate dateWithTimeIntervalSince1970:1]};
    NSDictionary* invalid=@{@"compatible":@NO,@"date":NSDate.date,@"filename":@"3"};
    NSDictionary* history=@{@"compatible":@YES,@"date":NSDate.date,@"filename":@"4",@"history":@YES};
    Check(CaraNewestCheckpoint(@[invalid,valid,history,stale])==valid && !CaraNewestCheckpoint(@[history,invalid]),@"only the newest compatible checkpoint and its own preview");
    [store trackPlayingGame:local uptime:190];
    [store trackPlayingGame:opened uptime:192.5];
    [store trackPlayingGame:nil uptime:193];
    Check([[store metadataForGame:local][@"playSeconds"] doubleValue]==22.5 &&
          [[store metadataForGame:opened][@"playSeconds"] doubleValue]==.5,
          @"switching titles flushes partial heartbeats to the correct title");
    NSDictionary* equal=@{@"date":valid[@"date"],@"filename":@"0",@"compatible":@YES};
    Check(CaraNewestCheckpoint(@[valid,equal])==equal && CaraNewestCheckpoint(@[equal,valid])==equal,@"deterministic slot tie break");
    NSURL* save=[docs URLByAppendingPathComponent:@"cara/sdmc/save.dat"]; Put(save);
    NSURL* state=[docs URLByAppendingPathComponent:@"cara/states/example.carastate"]; Put(state);
    NSData* romBefore=[NSData dataWithContentsOfURL:local];
    [store setDisplayTitle:@"  My Game Collection Title\n" forGame:local];
    store=[[CaraLibraryStore alloc] initWithDocuments:docs defaults:defaults];
    Check([[store metadataForGame:local][@"playSeconds"] doubleValue]==22.5,@"playtime survives relaunch");
    Check([[store displayTitleOverrideForGame:local] isEqual:@"My Game Collection Title"],@"custom display title is trimmed and retained");
    Check([[store metadataForGame:local][@"favorite"] boolValue] && [store metadataForGame:local][@"lastPlayed"],@"rename preserves metadata");
    Check([[NSData dataWithContentsOfURL:local] isEqual:romBefore] &&
        [NSFileManager.defaultManager fileExistsAtPath:save.path] &&
        [NSFileManager.defaultManager fileExistsAtPath:state.path],@"renaming keeps the ROM path, bytes, saves, and states");
    [store setDisplayTitle:@" \n " forGame:local];
    Check(![store displayTitleOverrideForGame:local] && [[store metadataForGame:local][@"favorite"] boolValue],@"blank title clears only the display override");
    [store removeGame:local]; Check(Scan(store).count==3 && [NSFileManager.defaultManager fileExistsAtPath:local.path],@"removal hides scanned games without deleting ROM");
    store=[[CaraLibraryStore alloc] initWithDocuments:docs defaults:defaults]; Check(Scan(store).count==3,@"hidden games survive relaunch");
    Check([store rememberGame:local error:&error] && Scan(store).count==4,@"explicit re-add restores hidden file");
    Check([store deleteGameFile:local error:&error] && ![NSFileManager.defaultManager fileExistsAtPath:local.path] && Scan(store).count==3,@"explicit delete removes only requested fixture ROM");
    Check([NSFileManager.defaultManager fileExistsAtPath:save.path] && [NSFileManager.defaultManager fileExistsAtPath:state.path],@"game removal and deletion preserve saves and states");
    Put([store.defaultFolder URLByAppendingPathComponent:@"Nested/Compressed.Z3DS"]);
    Put([store.defaultFolder URLByAppendingPathComponent:@"Second cartridge.zcci"]);
    Put([store.defaultFolder URLByAppendingPathComponent:@"Third cartridge.7Z"]);
    Check(Scan(store).count==6,@"case-insensitive Z3DS, ZCCI and 7z library discovery");
    NSURL* baseCIA=[store.defaultFolder URLByAppendingPathComponent:@"Base.CIA"];
    NSURL* updateCIA=[store.defaultFolder URLByAppendingPathComponent:@"Update.cia"];
    Put(baseCIA); Put(updateCIA);
    store.playableCiaID=^NSString*(NSURL* item) { return [item.lastPathComponent isEqual:baseCIA.lastPathComponent] ? @"0004000000137E00" : nil; };
    Check(Scan(store).count==7,@"the library includes only CIAs classified as playable");
    Check(![store rememberGame:updateCIA error:&error] && [store rememberGame:baseCIA error:&error],
          @"only playable CIAs can be bookmarked as games");
    NSURL* cart=[store.defaultFolder URLByAppendingPathComponent:@"Renamed.3ds"];
    NSMutableData* data=[NSMutableData dataWithLength:1536];
    [data replaceBytesInRange:NSMakeRange(256,4) withBytes:"NCSD"];
    [data replaceBytesInRange:NSMakeRange(0x120,1) withBytes:"\x02"];
    [data replaceBytesInRange:NSMakeRange(1024+256,4) withBytes:"NCCH"];
    uint64_t program=CFSwapInt64HostToLittle(0x0004000000147100ULL);
    [data replaceBytesInRange:NSMakeRange(1024+0x118,8) withBytes:&program];
    Check([data writeToURL:cart atomically:YES],@"write cartridge header");
    NSArray* ids=[Scan(store) valueForKey:@"reportID"];
    Check([ids containsObject:@"0004000000147100"] && [ids containsObject:@"0004000000137E00"],
          @"report lookup before launch for renamed cartridge and base CIA");
    data.length=1024;
    Check([data writeToURL:cart atomically:YES] && ![[Scan(store) valueForKey:@"reportID"] containsObject:@"0004000000147100"],
          @"a truncated replacement cannot inherit a report");
    [NSFileManager.defaultManager removeItemAtURL:root error:nil];
    puts("PASS: checkpoint choice, monotonic playtime, title changes, Roms creation, nested/legacy discovery, bookmarks, external file registration, deduplication and non-destructive folder selection (local simulation)");
} }
